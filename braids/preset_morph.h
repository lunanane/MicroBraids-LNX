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
// Preset morph: when the CV recalls a preset, its amounts (FLT, RESO, FM,
// COL, VCA, DRIV, SUB, ASYM, JITR) glide there from wherever they are, in a
// straight line over the MORF time; the switches (WAVE, FILT, AMOD, ...)
// change at once. A new recall mid-glide starts from where the sound is.
// Otherwise the amounts follow the menu at once.
//
// The sound reads the amounts from here in 1/256 steps (0..3840 for
// 0..15). Runs once per block (4 kHz).

#ifndef BRAIDS_PRESET_MORPH_H_
#define BRAIDS_PRESET_MORPH_H_

#include "stmlib/stmlib.h"

#include "braids/settings.h"

namespace braids {

enum MorphAmount {
  MORPH_FILTER_DEPTH,
  MORPH_RESONANCE,
  MORPH_FM_DEPTH,
  MORPH_COLOR_DEPTH,
  MORPH_VCA_DEPTH,
  MORPH_DRIVE,
  MORPH_SUB,
  MORPH_ASYM,
  MORPH_JITTER,
  MORPH_LAST
};

const Setting kMorphSettings[MORPH_LAST] = {
  SETTING_AD_TIMBRE,
  SETTING_FILTER_RESONANCE,
  SETTING_AD_FM,
  SETTING_AD_COLOR,
  SETTING_AD_VCA,
  SETTING_DRIVE,
  SETTING_SUB,
  SETTING_ENV_ASYM,
  SETTING_ENV_JITTER,
};

// MORF 0..15 in tenths of a second: off, 0.1 s .. 10 s.
const uint8_t kMorphTenths[16] = {
  0, 1, 2, 3, 5, 7, 10, 15, 20, 30, 40, 50, 60, 70, 80, 100 };

class PresetMorph {
 public:
  PresetMorph() { }
  ~PresetMorph() { }

  void Init() {
    remaining_ = 0;
    Process();
  }

  // A preset was just loaded into the settings: glide to it.
  void Start() {
    remaining_ = kMorphTenths[settings.GetValue(SETTING_MORPH_TIME)] * 400;
  }

  // The amounts follow the menu at once again (LOAD auditions instantly).
  void Stop() {
    remaining_ = 0;
  }

  void Process() {
    for (uint8_t i = 0; i < MORPH_LAST; ++i) {
      int32_t target = static_cast<int32_t>(
          settings.GetValue(kMorphSettings[i])) << 20;
      if (remaining_) {
        // The rest of the way in equal steps: a straight line, which also
        // follows the menu if the amount is turned mid-glide.
        value_[i] += (target - value_[i]) / static_cast<int32_t>(remaining_);
      } else {
        value_[i] = target;
      }
    }
    if (remaining_) {
      --remaining_;
    }
  }

  // 0..3840 (0..15 in 1/256 steps).
  inline int32_t value(MorphAmount amount) const {
    return value_[amount] >> 12;
  }

 private:
  int32_t value_[MORPH_LAST];  // 0..15 << 20
  uint32_t remaining_;  // blocks

  DISALLOW_COPY_AND_ASSIGN(PresetMorph);
};

}  // namespace braids

#endif  // BRAIDS_PRESET_MORPH_H_
