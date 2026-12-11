// Copyright 2026 MicroBraids-LNX.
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
// Preset record and bit packing. No hardware here, so the host test
// (test_host/preset_test.cc) can check it.

#ifndef BRAIDS_PRESET_PACK_H_
#define BRAIDS_PRESET_PACK_H_

#include <stdint.h>
#include <string.h>

namespace braids {

// Bits stored per menu setting, in Setting order (settings.h). These widths
// are the preset format: never change one, or presets saved earlier load
// wrong. A new setting appends its width at the end (it reads 0 from older
// presets). 0 = not stored (BRIG: display brightness is not part of a voice).
// Each width leaves room above today's maximum.
const uint8_t kPresetBits[] = {
  7,  // WAVE (0..46)
  3,  // BITS (0..6)
  3,  // RATE (0..6)
  4,  // FLT (0..15)
  1,  // TSRC
  3,  // TDLY (0..6)
  1,  // META
  3,  // RANG (0..3)
  3,  // OCTV (0..4)
  6,  // QNTZ (0..48)
  1,  // FLAT
  4,  // ASYM
  3,  // SIGN (0..4)
  0,  // BRIG: not stored
  4,  // FILT (0..4)
  4,  // RESO
  4,  // FM
  4,  // COL
  4,  // VCA
  4,  // ROOT (0..11)
  4,  // JITR
  3,  // PATH (0..3)
  4,  // DRIV
  4,  // SUB
  5,  // AMOD (0..8)
  0,  // MORF: not stored (how presets arrive is not part of a voice)
  4,  // ENV (0..15)
};
const uint8_t kPresetNumSettings = sizeof(kPresetBits);
const uint8_t kPresetPackedBytes = 12;  // 96 bits, 90 used

// One preset in flash, 16 bytes, written as half-words.
struct PresetRecord {
  uint16_t state;  // see PresetState
  int16_t cv;  // FM jack ADC code when it was saved
  uint8_t packed[kPresetPackedBytes];
};

enum PresetState {
  PRESET_EMPTY = 0xffff,  // erased flash
  PRESET_WITH_CV = 0x5a5a,  // recalled when the FM jack comes to its CV
  PRESET_NO_CV = 0x0000,  // menu only. Flash can turn any half-word into
                          // 0x0000 without an erase: detaching is cheap.
};

inline void PackPreset(const uint8_t* values, uint8_t* packed) {
  memset(packed, 0, kPresetPackedBytes);
  uint16_t bit = 0;
  for (uint8_t i = 0; i < kPresetNumSettings; ++i) {
    for (uint8_t b = 0; b < kPresetBits[i]; ++b, ++bit) {
      if ((values[i] >> b) & 1) {
        packed[bit >> 3] |= 1 << (bit & 7);
      }
    }
  }
}

inline void UnpackPreset(const uint8_t* packed, uint8_t* values) {
  uint16_t bit = 0;
  for (uint8_t i = 0; i < kPresetNumSettings; ++i) {
    uint8_t value = 0;
    for (uint8_t b = 0; b < kPresetBits[i]; ++b, ++bit) {
      if ((packed[bit >> 3] >> (bit & 7)) & 1) {
        value |= 1 << b;
      }
    }
    values[i] = value;
  }
}

}  // namespace braids

#endif  // BRAIDS_PRESET_PACK_H_
