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
// Signals run at an int16 sample << 10 (so int16 full scale is 2^25, with
// 64x headroom for resonant states: a BP12 state at full resonance swings
// about 30x the input). Inner loops use one 32x32 -> high-32
// multiply per coefficient (MulHi): g and G are below 0.5, so they fit as
// Q32 fractions; larger coefficients are Q29/Q31 and the product is shifted
// back. The soft limiters use 32-bit integer multiplies on the 16-bit scale.
// Coefficients are computed once per block (64-bit maths, Q28 tables) and
// interpolated per sample, so fast envelope sweeps do not step.
//
// Cost on the Cortex-M3, counted from the disassembly: about 60 cycles per
// sample for the 2-pole and 100 for the 4-pole, about half of step2's.

#ifndef BRAIDS_FILTER_H_
#define BRAIDS_FILTER_H_

#include <stdint.h>
#include <stddef.h>

#include "stmlib/stmlib.h"

#include "braids/filter_tables.h"

namespace braids {

enum FilterType {
  FILTER_LP12,
  FILTER_LP24,
  FILTER_BP12,
  FILTER_HP12,
  FILTER_OFF,
  FILTER_LAST
};

// Highest cutoff, in 1/128 semitones (MIDI note 128, 13.3 kHz).
const int32_t kFilterMaxNote = 128 << 7;

// Internal signal scale: an int16 sample << kFilterShift.
const int kFilterShift = 10;

class Filter {
 public:
  Filter() { }
  ~Filter() { }

  void Init() {
    for (int i = 0; i < 4; ++i) {
      s_[i] = 0;
    }
    first_block_ = true;
    type_ = FILTER_OFF;
  }

  // note: cutoff in 1/128 semitones (60 << 7 = middle C, 261.6 Hz).
  // resonance: 0..3840, RESO 0..15 in 1/256 steps (a preset morph glides
  // it); the tables are interpolated.
  void Process(FilterType type, int32_t note, int32_t resonance,
               int16_t* buffer, size_t size) {
    if (type >= FILTER_OFF) {
      type_ = FILTER_OFF;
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
    } else if (note >= kFilterMaxNote) {
      note = kFilterMaxNote - 1;
    }
    int32_t index = note >> 7;
    int32_t frac = note & 127;
    int32_t a = lut_filter_g[index];
    int32_t g = a + (((lut_filter_g[index + 1] - a) * frac) >> 7);
    if (type == FILTER_LP24) {
      Process4Pole(g, resonance, buffer, size);
    } else {
      Process2Pole(type, g, resonance, buffer, size);
    }
    first_block_ = false;
  }

 private:
  // Block-rate maths, Q28.
  static inline int32_t Mul(int32_t a, int32_t b) {
    return static_cast<int32_t>((static_cast<int64_t>(a) * b) >> 28);
  }

  // Sample-rate maths: the high word of a 32x32 product, one SMULL.
  static inline int32_t MulHi(int32_t a, int32_t b) {
    return static_cast<int32_t>((static_cast<int64_t>(a) * b) >> 32);
  }

  // A 16-entry table at a position in 1/256 steps (0..3840).
  static inline int32_t Lookup(const int32_t* table, int32_t position) {
    int32_t i = position >> 8;
    if (i >= 15) {
      return table[15];
    }
    int32_t a = table[i];
    return a + static_cast<int32_t>(
        (static_cast<int64_t>(table[i + 1] - a) * (position & 255)) >> 8);
  }

  // 1 / x for x in Q28 between 1 and about 8, result Q28. A 32-bit division
  // (one hardware UDIV; a 64-bit one would pull in a libgcc routine), good
  // to about 1/65000.
  static inline int32_t Reciprocal(int32_t x) {
    uint32_t d = static_cast<uint32_t>(x) >> 12;  // Q16
    return static_cast<int32_t>((0xffffffffUL / d) << 12);
  }

  // The cubic x - 4/27 x^3 needs only its correction term, 4/27 x^3, which
  // is small: it is computed on a 16-bit scale (1.0 = 16384, |a| <= 1.5),
  // signed, so there is no branch on the sign, and every product fits 32
  // bits. The result is rounded to nearest: a plain shift rounds negative
  // values down, an offset of up to 2 LSB on every negative sample, which
  // shows against the quiet output of a nearly closed filter.
  static inline int32_t SignedCubicCorrection(int32_t a) {
    int32_t a2 = (a * a) >> 14;
    int32_t a3 = (a2 * a) >> 14;
    return (a3 * 4855 + 16384) >> 15;  // 4/27 in Q15
  }

  // y = x - 4/27 x^3, flat beyond +/-1.5 (where it reaches +/-1), with
  // 1.0 = twice int16 full scale. At int16 full scale this bends the
  // wave by about 4%. Clamped first, then one branchless cubic (step 13:
  // the LP24 loop ran a branch per sign and range).
  static inline int32_t Saturate(int32_t x) {
    const int32_t kLimit = 3 << (kFilterShift + 15);  // 1.5
    x = x > kLimit ? kLimit : x;
    x = x < -kLimit ? -kLimit : x;
    return x - (SignedCubicCorrection(x >> (kFilterShift + 2))
        << (kFilterShift + 2));
  }

  // Back to int16 through a soft limiter, the same cubic with 1.0 at int16
  // full scale: unity for normal levels (a full-scale wave loses about
  // 1.4 dB at its tips), and resonant peaks that would go past full scale
  // round off instead of clipping hard.
  static inline int16_t Output(int32_t x) {
    int32_t y = x >> kFilterShift;  // int16 scale
    y = y > 49152 ? 49152 : y;
    y = y < -49152 ? -49152 : y;
    y -= SignedCubicCorrection(y >> 1) << 1;
    return y > 32767 ? 32767 : y;
  }

  void Process2Pole(FilterType type, int32_t g, int32_t resonance,
                    int16_t* buffer, size_t size) {
    const int32_t r2 = Lookup(lut_filter_damp, resonance) << 1;  // 2R, Q28
    int32_t h = Reciprocal((1 << 28) + Mul(r2, g) + Mul(g, g));
    // Per-sample coefficients: g as Q32 (g < 0.47), h as Q31 (h <= 1).
    const int32_t g32 = g << 4;
    const int32_t h31 = h >= (1 << 28) ? 0x7fffffff : h << 3;
    if (first_block_) {
      g_ = g32;
      h_ = h31;
    }
    const int32_t dg = (g32 - g_) / static_cast<int32_t>(size);
    const int32_t dh = (h31 - h_) / static_cast<int32_t>(size);
    const int32_t r2_29 = r2 << 1;  // 2R as Q29 (2R <= 2)
    int32_t gi = g_;
    int32_t hi = h_;
    int32_t s1 = s_[0];
    int32_t s2 = s_[1];
    for (size_t i = 0; i < size; ++i) {
      gi += dg;
      hi += dh;
      int32_t x = static_cast<int32_t>(buffer[i]) << kFilterShift;
      // (2R + g) s1, with 2R + g as Q29: r2_29 + gi / 8.
      int32_t damp = MulHi(s1, r2_29 + (gi >> 3)) << 3;  // gi > 0
      int32_t hp = MulHi(x - damp - s2, hi) << 1;
      int32_t v1 = MulHi(hp, gi);
      int32_t bp = v1 + s1;
      s1 = bp + v1;
      int32_t v2 = MulHi(bp, gi);
      int32_t lp = v2 + s2;
      s2 = lp + v2;
      int32_t out;
      if (type == FILTER_LP12) {
        out = lp;
      } else if (type == FILTER_BP12) {
        out = MulHi(bp, r2_29) << 3;  // unity gain at the peak
      } else {
        out = hp;
      }
      buffer[i] = Output(out);
    }
    s_[0] = s1;
    s_[1] = s2;
    g_ = g32;
    h_ = h31;
  }

  void Process4Pole(int32_t g, int32_t resonance, int16_t* buffer,
                    size_t size) {
    const int32_t k = Lookup(lut_filter_feedback, resonance);
    // One-pole TPT gain G = g / (1 + g); 1 / (1 + k G^4) solves the loop.
    const int32_t big_g = Mul(g, Reciprocal((1 << 28) + g));
    const int32_t g2 = Mul(big_g, big_g);
    const int32_t inv = Reciprocal((1 << 28) + Mul(k, Mul(g2, g2)));
    // Bass compensation: input gain 1 + 0.4 k.
    const int32_t comp = (1 << 28) + Mul(k, 107374182);  // 0.4 in Q28
    // The fourth stage's output, from the states s1..s4, is
    //   G^4 u + (1 - G) (G^3 s1 + G^2 s2 + G s3 + s4)
    // and the loop input u = sat((comp x - k S) / (1 + k G^4)), with S the
    // states' part. Folded per block: u = sat(a x - b S'), where
    //   a = comp * inv, b = k * inv * (1 - G), S' = G^3 s1 + ... + s4.
    // a, b in Q28 (a < 3, b < 4.3), G in Q32 (G < 0.32).
    const int32_t a = Mul(comp, inv);
    const int32_t b = Mul(Mul(k, inv), (1 << 28) - big_g);
    const int32_t g32 = big_g << 4;
    if (first_block_) {
      g_ = g32;
      h_ = a;
      b_ = b;
    }
    const int32_t dg = (g32 - g_) / static_cast<int32_t>(size);
    const int32_t da = (a - h_) / static_cast<int32_t>(size);
    const int32_t db = (b - b_) / static_cast<int32_t>(size);
    int32_t gi = g_;
    int32_t ai = h_;
    int32_t bi = b_;
    int32_t s1 = s_[0];
    int32_t s2 = s_[1];
    int32_t s3 = s_[2];
    int32_t s4 = s_[3];
    for (size_t i = 0; i < size; ++i) {
      gi += dg;
      ai += da;
      bi += db;
      int32_t s = MulHi(s1, gi) + s2;
      s = MulHi(s, gi) + s3;
      s = MulHi(s, gi) + s4;
      int32_t x = static_cast<int32_t>(buffer[i]) << kFilterShift;
      int32_t u = Saturate((MulHi(x, ai) - MulHi(s, bi)) << 4);
      int32_t v = MulHi(u - s1, gi);
      int32_t y = v + s1;
      s1 = y + v;
      v = MulHi(y - s2, gi);
      y = v + s2;
      s2 = y + v;
      v = MulHi(y - s3, gi);
      y = v + s3;
      s3 = y + v;
      v = MulHi(y - s4, gi);
      y = v + s4;
      s4 = y + v;
      buffer[i] = Output(y);
    }
    s_[0] = s1;
    s_[1] = s2;
    s_[2] = s3;
    s_[3] = s4;
    g_ = g32;
    h_ = a;
    b_ = b;
  }

  int32_t s_[4];
  int32_t g_;  // last block's coefficients, for interpolation
  int32_t h_;
  int32_t b_;
  bool first_block_;
  FilterType type_;

  DISALLOW_COPY_AND_ASSIGN(Filter);
};

}  // namespace braids

#endif  // BRAIDS_FILTER_H_
