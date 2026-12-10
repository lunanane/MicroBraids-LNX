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
// Voice presets: 99 slots holding every menu setting of a voice (not the
// calibration, the marquee or the display brightness), each optionally tied
// to the CV on the FM jack at the moment it was saved. When that CV comes
// back, the preset loads.
//
// Flash layout, just below the settings (0x801F000-0x8020000):
//   0x801E400  scratch page, used while rewriting a preset page
//   0x801E800  presets 1-64
//   0x801EC00  presets 65-99
// The firmware image must end below 0x801E400 (tools/ubraids_build.sh checks).
// The audio bootloader only erases the pages it writes, so presets survive
// firmware updates.

#ifndef BRAIDS_PRESET_H_
#define BRAIDS_PRESET_H_

#include "stmlib/stmlib.h"

#include "braids/preset_pack.h"

namespace braids {

const uint8_t kNumPresets = 99;
const int16_t kNoPreset = -1;

class Presets {
 public:
  Presets() { }
  ~Presets() { }

  void Init();

  bool used(int16_t slot) const {
    return record(slot)->state != PRESET_EMPTY;
  }
  bool has_cv(int16_t slot) const {
    return record(slot)->state == PRESET_WITH_CV;
  }
  int16_t last_loaded() const { return last_loaded_; }

  // The next used slot after (direction 1) or before (-1) slot, or
  // kNoPreset. Start from -1 or kNumPresets to find the first or last.
  int16_t Next(int16_t slot, int8_t direction) const;
  int16_t FirstEmpty() const;

  // Into the settings in RAM; nothing is written to flash.
  void Load(int16_t slot);
  // The current settings into a slot. fm_cv is the FM jack's ADC code: away
  // from 0 V the preset is tied to it, and any other preset tied to the
  // same CV lets go of it. Returns whether it was tied to the CV.
  bool Save(int16_t slot, int16_t fm_cv);

  // The settings as they were before the LOAD menu started auditioning.
  void Backup();
  void Restore();

  // Called once per block with the FM jack's ADC code. When the CV settles
  // near a saved preset's CV (and it is not the preset the CV last loaded),
  // that preset loads. Returns the slot loaded, or kNoPreset.
  int16_t Poll(int16_t fm_cv);

  // "L 12" style: a letter, a flag character, the slot number (1-99).
  static void Format(char letter, char flag, int16_t slot, char* text);

 private:
  static const PresetRecord* record(int16_t slot);
  static void Write(int16_t slot, const PresetRecord& r);
  // The preset matching fm_cv, or kNoPreset.
  int16_t Match(int16_t fm_cv) const;

  uint8_t backup_[kPresetPackedBytes];
  int16_t backup_slot_;
  int16_t last_loaded_;
  int16_t cv_anchor_;
  uint8_t cv_settle_;
  int16_t cv_preset_;

  DISALLOW_COPY_AND_ASSIGN(Presets);
};

extern Presets presets;

}  // namespace braids

#endif  // BRAIDS_PRESET_H_
