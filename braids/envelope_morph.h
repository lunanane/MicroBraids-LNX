// Copyright 2026 uBraids mod.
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
//
// -----------------------------------------------------------------------------
//
// One knob (FINE) morphs the AD envelope along a path through four corners:
//
//   short attack / short decay   (click, pluck)
//   short attack / long decay    (ringing pluck)
//   long attack  / long decay    (pad swell)
//   long attack  / short decay   (reverse swell that cuts off)
//
// Between the corners sit "detour" knots where the segment curves are bent
// differently from both neighbours, so the sweep passes through shapes a
// straight line between the corners would never reach.
//
// Times are indices into lut_env_portamento_increments (0 = fastest, 127 =
// slowest; at the 4 kHz block rate, 0 is under a millisecond and 127 about
// six seconds). Curves: +64 exponential (fast start), 0 linear, -64 slow
// start with a fast finish.

#ifndef BRAIDS_ENVELOPE_MORPH_H_
#define BRAIDS_ENVELOPE_MORPH_H_

#include "stmlib/stmlib.h"

namespace braids {

struct EnvelopeKnot {
  uint8_t attack;
  uint8_t decay;
  int8_t attack_curve;
  int8_t decay_curve;
};

const int kNumEnvelopeKnots = 7;

const EnvelopeKnot kEnvelopeKnots[kNumEnvelopeKnots] = {
  // Corner: short / short. Snappy rise, exponential drop: a click or pluck.
  { 0, 24, 64, 64 },
  // Detour: the decay stretches while its tail stays exponential, the attack
  // softens a little: plucked string.
  { 6, 70, 40, 64 },
  // Corner: short / long. Decay half linear: a ringing pluck that sustains
  // audibly before fading.
  { 10, 104, 16, 24 },
  // Detour: the attack lengthens with a slow start (bowed swell), the decay
  // goes linear: a breath.
  { 62, 108, -40, 0 },
  // Corner: long / long. Both RC-like: a pad.
  { 98, 110, 48, 48 },
  // Detour: the decay shortens but holds before it drops (slow start), the
  // attack swells late: a tide.
  { 104, 66, -24, -32 },
  // Corner: long / short. A late-rushing swell that is cut off: reverse
  // cymbal.
  { 100, 22, -64, 64 },
};

struct EnvelopeMorph {
  int32_t attack;  // 8.8 index
  int32_t decay;  // 8.8 index
  int8_t attack_curve;
  int8_t decay_curve;
};

// position: 0..65535 along the path.
inline void ComputeEnvelopeMorph(uint16_t position, EnvelopeMorph* out) {
  uint32_t scaled = static_cast<uint32_t>(position) * (kNumEnvelopeKnots - 1);
  uint32_t index = scaled >> 16;
  int32_t frac = (scaled >> 8) & 0xff;  // 0..255
  if (index >= kNumEnvelopeKnots - 1) {
    index = kNumEnvelopeKnots - 2;
    frac = 256;
  }
  const EnvelopeKnot& a = kEnvelopeKnots[index];
  const EnvelopeKnot& b = kEnvelopeKnots[index + 1];
  out->attack = (a.attack << 8) + (b.attack - a.attack) * frac;
  out->decay = (a.decay << 8) + (b.decay - a.decay) * frac;
  out->attack_curve = a.attack_curve +
      (((b.attack_curve - a.attack_curve) * frac) >> 8);
  out->decay_curve = a.decay_curve +
      (((b.decay_curve - a.decay_curve) * frac) >> 8);
}

}  // namespace braids

#endif  // BRAIDS_ENVELOPE_MORPH_H_
