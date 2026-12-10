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
// Voice presets, see preset.h.

#include "braids/preset.h"

#include <stm32f10x_conf.h>

#include "stmlib/system/flash_programming.h"

#include "braids/settings.h"

namespace braids {

// Every editable setting has a width in the preset format.
typedef char PresetSettingsCheck[
    kPresetNumSettings == SETTING_LAST_EDITABLE_SETTING + 1 ? 1 : -1];
typedef char PresetRecordCheck[sizeof(PresetRecord) == 16 ? 1 : -1];
typedef char PresetBitsCheck[kPresetPackedBytes * 8 >= 86 ? 1 : -1];

const uint32_t kPresetScratch = 0x801E400;
const uint32_t kPresetBase = 0x801E800;

// Reading flash. The host test (test_host/preset_flash_test.cc) maps the
// three pages onto an array that obeys the flash's programming rules.
#ifdef PRESET_TEST_FLASH
extern uint8_t preset_test_flash[];
#define FLASH_AT(address) (preset_test_flash + ((address) - kPresetScratch))
#else
#define FLASH_AT(address) (address)
#endif  // PRESET_TEST_FLASH

// FM jack ADC codes (12 bits over the input range).
const int16_t kCvMatch = 24;  // a CV within this of a preset's loads it
const int16_t kCvNoCv = 48;  // within this of 0 V: saved without a CV
const int16_t kCvBand = 4;  // moving less than this is noise
const uint8_t kCvSettleBlocks = 4;  // 1 ms still before a preset loads

/* static */
const PresetRecord* Presets::record(int16_t slot) {
  return reinterpret_cast<const PresetRecord*>(
      FLASH_AT(kPresetBase + slot * sizeof(PresetRecord)));
}

// The settings to and from the packed form (one copy each, not inlined:
// flash is short).
static void __attribute__((noinline)) PackSettings(uint8_t* packed) {
  uint8_t values[kPresetNumSettings];
  for (uint8_t i = 0; i < kPresetNumSettings; ++i) {
    values[i] = settings.GetValue(static_cast<Setting>(i));
  }
  PackPreset(values, packed);
}

static void __attribute__((noinline)) UnpackSettings(const uint8_t* packed) {
  uint8_t values[kPresetNumSettings];
  UnpackPreset(packed, values);
  for (uint8_t i = 0; i < kPresetNumSettings; ++i) {
    if (kPresetBits[i]) {
      Setting setting = static_cast<Setting>(i);
      settings.SetValue(setting, Settings::metadata(setting).Clip(values[i]));
    }
  }
}

// One flash page to another, leaving out [skip_from, skip_to) and the
// half-words that are still erased.
static void CopyPage(
    uint32_t from, uint32_t to, uint32_t skip_from, uint32_t skip_to) {
  for (uint32_t offset = 0; offset < PAGE_SIZE; offset += 2) {
    if (offset >= skip_from && offset < skip_to) {
      continue;
    }
    uint16_t word = *reinterpret_cast<const volatile uint16_t*>(
        FLASH_AT(from + offset));
    if (word != 0xffff) {
      FLASH_ProgramHalfWord(to + offset, word);
    }
  }
}

void Presets::Init() {
  last_loaded_ = kNoPreset;
  cv_anchor_ = 0;
  cv_settle_ = 0;
  cv_preset_ = kNoPreset;
}

int16_t Presets::Next(int16_t slot, int8_t direction) const {
  for (slot += direction; slot >= 0 && slot < kNumPresets; slot += direction) {
    if (used(slot)) {
      return slot;
    }
  }
  return kNoPreset;
}

int16_t Presets::FirstEmpty() const {
  for (int16_t slot = 0; slot < kNumPresets; ++slot) {
    if (!used(slot)) {
      return slot;
    }
  }
  return 0;
}

void Presets::Load(int16_t slot) {
  UnpackSettings(record(slot)->packed);
  last_loaded_ = slot;
}

void Presets::Backup() {
  PackSettings(backup_);
  backup_slot_ = last_loaded_;
}

void Presets::Restore() {
  UnpackSettings(backup_);
  last_loaded_ = backup_slot_;
}

/* static */
void Presets::Write(int16_t slot, const PresetRecord& r) {
  uint32_t address = kPresetBase + slot * sizeof(PresetRecord);
  const uint16_t* words = reinterpret_cast<const uint16_t*>(&r);
  const volatile uint16_t* old =
      reinterpret_cast<const volatile uint16_t*>(FLASH_AT(address));
  bool blank = true;
  for (uint8_t i = 0; i < sizeof(PresetRecord) / 2; ++i) {
    blank = blank && old[i] == 0xffff;
  }
  if (!blank) {
    // Flash only turns 1s into 0s: rewrite the page through the scratch.
    uint32_t page = address - (address - kPresetBase) % PAGE_SIZE;
    uint32_t offset = address - page;
    FLASH_ErasePage(kPresetScratch);
    CopyPage(page, kPresetScratch, offset, offset + sizeof(PresetRecord));
    FLASH_ErasePage(page);
    CopyPage(kPresetScratch, page, 0, 0);
  }
  for (uint8_t i = 0; i < sizeof(PresetRecord) / 2; ++i) {
    if (words[i] != 0xffff) {
      FLASH_ProgramHalfWord(address + 2 * i, words[i]);
    }
  }
}

bool Presets::Save(int16_t slot, int16_t fm_cv) {
  PresetRecord r;
  PackSettings(r.packed);
  int32_t from_zero = fm_cv - settings.data().fm_cv_offset;
  bool with_cv = from_zero > kCvNoCv || from_zero < -kCvNoCv;
  r.state = with_cv ? PRESET_WITH_CV : PRESET_NO_CV;
  r.cv = fm_cv;

  FLASH_Unlock();
  if (with_cv) {
    // One CV, one preset: the others there let go (0x0000 needs no erase).
    for (int16_t i = 0; i < kNumPresets; ++i) {
      int32_t d = record(i)->cv - fm_cv;
      if (i != slot && has_cv(i) && d <= kCvMatch && d >= -kCvMatch) {
        FLASH_ProgramHalfWord(
            kPresetBase + i * sizeof(PresetRecord), PRESET_NO_CV);
      }
    }
    cv_preset_ = slot;
  }
  Write(slot, r);
  last_loaded_ = slot;
  return with_cv;
}

int16_t Presets::Match(int16_t fm_cv) const {
  int16_t best = kNoPreset;
  int32_t best_distance = kCvMatch + 1;
  for (int16_t i = 0; i < kNumPresets; ++i) {
    if (has_cv(i)) {
      int32_t d = record(i)->cv - fm_cv;
      if (d < 0) {
        d = -d;
      }
      if (d < best_distance) {
        best_distance = d;
        best = i;
      }
    }
  }
  return best;
}

int16_t Presets::Poll(int16_t fm_cv) {
  int16_t d = fm_cv - cv_anchor_;
  if (d > kCvBand || d < -kCvBand) {
    cv_anchor_ = fm_cv;
    cv_settle_ = 0;
    return kNoPreset;
  }
  if (cv_settle_ >= kCvSettleBlocks || ++cv_settle_ < kCvSettleBlocks) {
    return kNoPreset;
  }
  // The CV just settled.
  int16_t slot = Match(fm_cv);
  if (slot == cv_preset_) {
    return kNoPreset;
  }
  cv_preset_ = slot;
  if (slot != kNoPreset) {
    Load(slot);
  }
  return slot;
}

/* static */
void Presets::Format(char letter, char flag, int16_t slot, char* text) {
  uint8_t number = slot + 1;
  text[0] = letter;
  text[1] = flag;
  text[2] = number >= 10 ? '0' + number / 10 : ' ';
  text[3] = '0' + number % 10;
  text[4] = '\0';
}

/* extern */
Presets presets;

}  // namespace braids
