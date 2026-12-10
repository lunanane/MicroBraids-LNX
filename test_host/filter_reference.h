// The step2 filter (before the step3 speed-up), kept for the host test to
// compare the new filter against. Generated from braids/filter.h at c6f5254.
// Copyright 2026 MicroBraids-LNX contributors.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// -----------------------------------------------------------------------------
//
// Output filter, after the oscillator and before the VCA. Two cores:
//
// - 2-pole state-variable filter (topology-preserving transform, so it stays
//   in tune and stable up to the top of the range). Low-, band- and high-pass
//   from the same core. Resonance stops short of self-oscillation and the
//   low end does not thin out as resonance goes up: the soft, round
//   character of an SEM-style filter.
// - 4-pole cascade of four one-pole stages with global feedback, solved
//   without the usual one-sample delay so the resonance stays on the cutoff.
//   The input is boosted with the feedback (bass compensation: at full
//   resonance the passband loses about 6 dB instead of 14) and goes through
//   a soft cubic saturator, which also bounds self-oscillation at the top
//   of the resonance range.
//
// Signals run in Q23 at half scale (an int16 sample << 7), coefficients in
// Q28. Coefficients are computed once per block and interpolated per sample,
// so fast envelope sweeps do not step. A soft limiter on the output keeps
// resonant peaks from clipping hard.

#ifndef BRAIDS_FILTER_REF_H_
#define BRAIDS_FILTER_REF_H_

#include <stdint.h>
#include <stddef.h>

#include "stmlib/stmlib.h"

#include "braids/filter_tables.h"

namespace braids_ref {
using braids::lut_filter_g; using braids::lut_filter_damp; using braids::lut_filter_feedback;

enum FilterTypeUnused {
  RFILTER_LP12,
  RFILTER_LP24,
  RFILTER_BP12,
  RFILTER_HP12,
  RFILTER_OFF,
  RFILTER_LAST
};

// Highest cutoff, in 1/128 semitones (MIDI note 128, 13.3 kHz).
const int32_t kFilterMaxNoteRef = 128 << 7;

class Filter {
 public:
  Filter() { }
  ~Filter() { }

  void Init() {
    for (int i = 0; i < 4; ++i) {
      s_[i] = 0;
    }
    first_block_ = true;
    type_ = braids::FILTER_OFF;
  }

  // note: cutoff in 1/128 semitones (60 << 7 = middle C, 261.6 Hz).
  // resonance: 0..15.
  void Process(braids::FilterType type, int32_t note, int32_t resonance,
               int16_t* buffer, size_t size) {
    if (type >= braids::FILTER_OFF) {
      type_ = braids::FILTER_OFF;
      return;
    }
    if (type != type_) {
      // New core: start from silence, and do not glide from coefficients
      // that meant something else.
      Init();
      type_ = type;
    }
    if (note < 0) {
      note = 0;
    } else if (note >= kFilterMaxNoteRef) {
      note = kFilterMaxNoteRef - 1;
    }
    int32_t index = note >> 7;
    int32_t frac = note & 127;
    int32_t a = lut_filter_g[index];
    int32_t g = a + (((lut_filter_g[index + 1] - a) * frac) >> 7);
    if (type == braids::FILTER_LP24) {
      Process4Pole(g, resonance, buffer, size);
    } else {
      Process2Pole(type, g, resonance, buffer, size);
    }
    first_block_ = false;
  }

 private:
  static inline int32_t Mul(int32_t a, int32_t b) {
    return static_cast<int32_t>((static_cast<int64_t>(a) * b) >> 28);
  }

  // 1 / x for x in Q28 between 1 and about 8, result Q28. A 32-bit division
  // (one hardware UDIV; a 64-bit one would pull in a libgcc routine), good
  // to about 1/65000.
  static inline int32_t Reciprocal(int32_t x) {
    uint32_t d = static_cast<uint32_t>(x) >> 12;  // Q16
    return static_cast<int32_t>((0xffffffffUL / d) << 12);
  }

  // y = x - 4/27 x^3, flat beyond +/-1.5 (where it reaches +/-1). Q23. At
  // the half-scale input level this bends a full-scale wave by about 4%.
  static inline int32_t Saturate(int32_t x) {
    const int32_t kLimit = 3 << 22;  // 1.5
    if (x >= kLimit) {
      return 1 << 23;
    } else if (x <= -kLimit) {
      return -(1 << 23);
    }
    int32_t x2 = static_cast<int32_t>((static_cast<int64_t>(x) * x) >> 23);
    int32_t x3 = static_cast<int32_t>((static_cast<int64_t>(x2) * x) >> 23);
    return x - Mul(x3, 39768741);  // 4/27 in Q28
  }

  // Back to int16 through a soft limiter: unity for normal levels (a full-
  // scale wave loses about 1.4 dB at its tips), and resonant peaks that
  // would go past full scale round off instead of clipping hard.
  static inline int16_t Output(int32_t x) {
    x = Saturate(x << 1) >> 8;
    if (x > 32767) {
      return 32767;
    } else if (x < -32768) {
      return -32768;
    }
    return x;
  }

  void Process2Pole(braids::FilterType type, int32_t g, int32_t resonance,
                    int16_t* buffer, size_t size) {
    const int32_t r2 = lut_filter_damp[resonance] << 1;  // 2R
    const int32_t h = Reciprocal((1 << 28) + Mul(r2, g) + Mul(g, g));
    if (first_block_) {
      g_ = g;
      h_ = h;
    }
    const int32_t dg = (g - g_) / static_cast<int32_t>(size);
    const int32_t dh = (h - h_) / static_cast<int32_t>(size);
    int32_t gi = g_;
    int32_t hi = h_;
    int32_t s1 = s_[0];
    int32_t s2 = s_[1];
    for (size_t i = 0; i < size; ++i) {
      gi += dg;
      hi += dh;
      int32_t x = Saturate(static_cast<int32_t>(buffer[i]) << 7);
      int32_t hp = Mul(x - Mul(r2 + gi, s1) - s2, hi);
      int32_t v1 = Mul(gi, hp);
      int32_t bp = v1 + s1;
      s1 = bp + v1;
      int32_t v2 = Mul(gi, bp);
      int32_t lp = v2 + s2;
      s2 = lp + v2;
      int32_t out;
      if (type == braids::FILTER_LP12) {
        out = lp;
      } else if (type == braids::FILTER_BP12) {
        out = Mul(r2, bp);  // unity gain at the peak
      } else {
        out = hp;
      }
      buffer[i] = Output(out);
    }
    s_[0] = s1;
    s_[1] = s2;
    g_ = g;
    h_ = h;
  }

  void Process4Pole(int32_t g, int32_t resonance, int16_t* buffer,
                    size_t size) {
    const int32_t k = lut_filter_feedback[resonance];
    // One-pole TPT gain G = g / (1 + g); 1 / (1 + k G^4) solves the loop.
    const int32_t big_g = Mul(g, Reciprocal((1 << 28) + g));
    const int32_t g2 = Mul(big_g, big_g);
    const int32_t inv = Reciprocal((1 << 28) + Mul(k, Mul(g2, g2)));
    // Bass compensation: input gain 1 + 0.4 k.
    const int32_t comp = (1 << 28) + Mul(k, 107374182);  // 0.4 in Q28
    if (first_block_) {
      g_ = big_g;
      h_ = inv;
    }
    const int32_t dg = (big_g - g_) / static_cast<int32_t>(size);
    const int32_t dinv = (inv - h_) / static_cast<int32_t>(size);
    int32_t gi = g_;
    int32_t invi = h_;
    int32_t s1 = s_[0];
    int32_t s2 = s_[1];
    int32_t s3 = s_[2];
    int32_t s4 = s_[3];
    for (size_t i = 0; i < size; ++i) {
      gi += dg;
      invi += dinv;
      // Part of the fourth stage's output that comes from the states.
      int32_t s = Mul(gi, s1) + s2;
      s = Mul(gi, s) + s3;
      s = Mul(gi, s) + s4;
      s = Mul((1 << 28) - gi, s);
      int32_t x = Mul(static_cast<int32_t>(buffer[i]) << 7, comp);
      int32_t u = Saturate(Mul(x - Mul(k, s), invi));
      int32_t v = Mul(u - s1, gi);
      int32_t y = v + s1;
      s1 = y + v;
      v = Mul(y - s2, gi);
      y = v + s2;
      s2 = y + v;
      v = Mul(y - s3, gi);
      y = v + s3;
      s3 = y + v;
      v = Mul(y - s4, gi);
      y = v + s4;
      s4 = y + v;
      buffer[i] = Output(y);
    }
    s_[0] = s1;
    s_[1] = s2;
    s_[2] = s3;
    s_[3] = s4;
    g_ = big_g;
    h_ = inv;
  }

  int32_t s_[4];
  int32_t g_;  // last block's coefficients, for interpolation
  int32_t h_;
  bool first_block_;
  braids::FilterType type_;

  DISALLOW_COPY_AND_ASSIGN(Filter);
};

}  // namespace braids

#endif  // BRAIDS_FILTER_REF_H_
