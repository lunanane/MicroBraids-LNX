// Copyright 2012 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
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
// See http://creativecommons.org/licenses/MIT/ for more information.

#ifndef BRAIDS_ENVELOPE_H_
#define BRAIDS_ENVELOPE_H_

#include "stmlib/stmlib.h"

#include "stmlib/utils/dsp.h"

#include "braids/resources.h"

namespace braids {

using namespace stmlib;

enum EnvelopeSegment {
  ENV_SEGMENT_ATTACK = 0,
  ENV_SEGMENT_DECAY = 1,
  ENV_SEGMENT_DEAD = 2,
  ENV_NUM_SEGMENTS,
};

class Envelope {
 public:
  Envelope() { }
  ~Envelope() { }

  void Init() {
    target_[ENV_SEGMENT_ATTACK] = 65535;
    target_[ENV_SEGMENT_DECAY] = 0;
    target_[ENV_SEGMENT_DEAD] = 0;
    increment_[ENV_SEGMENT_DEAD] = 0;
    curve_[ENV_SEGMENT_ATTACK] = 64;
    curve_[ENV_SEGMENT_DECAY] = 64;
    curve_[ENV_SEGMENT_DEAD] = 0;
  }

  inline EnvelopeSegment segment() const {
    return static_cast<EnvelopeSegment>(segment_);
  }

  inline void Update(int32_t a, int32_t d) {
    increment_[ENV_SEGMENT_ATTACK] = lut_env_portamento_increments[a];
    increment_[ENV_SEGMENT_DECAY] = lut_env_portamento_increments[d];
    curve_[ENV_SEGMENT_ATTACK] = 64;
    curve_[ENV_SEGMENT_DECAY] = 64;
  }

  // Times as 8.8 fixed-point indices into the 128-step rate table (so the
  // FINE knob sweeps smoothly between table steps), and a curve per segment:
  //   +64: exponential, fast start (RC charge / discharge, the Braids default)
  //     0: linear
  //   -64: inverted exponential, slow start then a fast finish
  inline void UpdateMorph(
      int32_t a_8_8, int32_t d_8_8, int8_t a_curve, int8_t d_curve) {
    increment_[ENV_SEGMENT_ATTACK] = Increment(a_8_8);
    increment_[ENV_SEGMENT_DECAY] = Increment(d_8_8);
    curve_[ENV_SEGMENT_ATTACK] = a_curve;
    curve_[ENV_SEGMENT_DECAY] = d_curve;
  }
  
  inline void Trigger(EnvelopeSegment segment) {
    if (segment == ENV_SEGMENT_DEAD) {
      value_ = 0;
    }
    a_ = value_;
    b_ = target_[segment];
    segment_ = segment;
    phase_ = 0;
  }

  inline uint16_t Render() {
    uint32_t increment = increment_[segment_];
    phase_ += increment;
    if (phase_ < increment) {
      value_ = Mix(a_, b_, 65535);
      Trigger(static_cast<EnvelopeSegment>(segment_ + 1));
    }
    if (increment_[segment_]) {
      value_ = Mix(a_, b_, Shape(phase_, curve_[segment_]));
    }
    return value_;
  }
  
  inline uint16_t value() const { return value_; }

 private:
  static inline uint32_t Increment(int32_t index_8_8) {
    if (index_8_8 < 0) {
      index_8_8 = 0;
    } else if (index_8_8 > (127 << 8)) {
      index_8_8 = 127 << 8;
    }
    uint32_t i = index_8_8 >> 8;
    uint32_t frac = index_8_8 & 0xff;
    if (i == 127) {
      return lut_env_portamento_increments[127];
    }
    uint32_t a = lut_env_portamento_increments[i];
    uint32_t b = lut_env_portamento_increments[i + 1];
    // The table falls with the index (longer times): a >= b.
    return a - ((a - b) >> 8) * frac;
  }

  // Segment progress 0..65535 for a phase, bent by the curve.
  static inline uint16_t Shape(uint32_t phase, int8_t curve) {
    int32_t linear = phase >> 16;
    int32_t bent;
    int32_t amount;
    if (curve >= 0) {
      bent = Interpolate824(lut_env_expo, phase);
      amount = curve;
    } else {
      bent = 65535 - Interpolate824(lut_env_expo, ~phase);
      amount = -curve;
    }
    return linear + ((bent - linear) * amount >> 6);
  }

  int8_t curve_[ENV_NUM_SEGMENTS];

  // Phase increments for each segment.
  uint32_t increment_[ENV_NUM_SEGMENTS];
  
  // Value that needs to be reached at the end of each segment.
  uint16_t target_[ENV_NUM_SEGMENTS];
  
  // Current segment.
  size_t segment_;
  
  // Start and end value of the current segment.
  uint16_t a_;
  uint16_t b_;
  uint16_t value_;
  uint32_t phase_;

  DISALLOW_COPY_AND_ASSIGN(Envelope);
};

}  // namespace braids

#endif  // BRAIDS_ENVELOPE_H_
