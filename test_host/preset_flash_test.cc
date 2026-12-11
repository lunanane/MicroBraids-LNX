// Host check of the presets in flash (braids/preset.cc): saving into empty
// and used slots, the page rewrite through the scratch page (neighbours
// kept), one CV per preset, CV recall with settling and noise, and the LOAD
// menu's backup. The three flash pages are an array that obeys the STM32F1
// rules: a half-word can only be programmed when erased, or to 0x0000.
//
// Build (MSVC):
//   cl /I. /Itest_host/stub /DSTM32F10X_MD /DPRESET_TEST_FLASH
//      test_host/preset_flash_test.cc braids/preset.cc braids/settings.cc
//      braids/resources.cc

#include <cstdio>
#include <cstring>

#include <stm32f10x_conf.h>

#include "braids/preset.h"
#include "braids/preset_morph.h"
#include "braids/settings.h"

using namespace braids;

const uint32_t kFlashStart = 0x801E400;
const uint32_t kFlashSize = 3 * 1024;
namespace braids { uint8_t preset_test_flash[kFlashSize]; }
int erases = 0;
int errors = 0;

void FLASH_Unlock() { }

FLASH_Status FLASH_ErasePage(uint32_t address) {
  if (address < kFlashStart || address >= kFlashStart + kFlashSize ||
      (address - kFlashStart) % 1024) {
    printf("FAIL: erase outside the preset pages: %08x\n", address);
    ++errors;
    return 1;
  }
  memset(preset_test_flash + address - kFlashStart, 0xff, 1024);
  ++erases;
  return 0;
}

FLASH_Status FLASH_ProgramHalfWord(uint32_t address, uint16_t data) {
  if (address < kFlashStart || address + 2 > kFlashStart + kFlashSize ||
      address & 1) {
    printf("FAIL: write outside the preset pages: %08x\n", address);
    ++errors;
    return 1;
  }
  uint16_t* p = reinterpret_cast<uint16_t*>(
      preset_test_flash + address - kFlashStart);
  if (*p != 0xffff && data != 0) {
    printf("FAIL: programming a used half-word at %08x\n", address);
    ++errors;
    return 1;
  }
  *p = data;
  return 0;
}

FLASH_Status FLASH_ProgramWord(uint32_t address, uint32_t data) {
  printf("FAIL: settings storage touched\n");
  ++errors;
  return 1;
}

int failures = 0;

void Check(bool ok, const char* what) {
  if (!ok) {
    printf("FAIL: %s\n", what);
    ++failures;
  }
}

// A distinct voice per seed.
void SetVoice(int seed) {
  settings.SetValue(SETTING_OSCILLATOR_SHAPE, (seed * 7) % 40);
  settings.SetValue(SETTING_FILTER_TYPE, seed % 5);
  settings.SetValue(SETTING_FILTER_RESONANCE, (seed * 3) % 16);
  settings.SetValue(SETTING_DRIVE, (seed * 5) % 16);
  settings.SetValue(SETTING_ASYM_MODE, seed % 9);
  settings.SetValue(SETTING_QUANTIZER_SCALE, (seed * 11) % 49);
  settings.SetValue(SETTING_ENV_JITTER, (seed * 13) % 16);
}

bool IsVoice(int seed) {
  return settings.GetValue(SETTING_OSCILLATOR_SHAPE) == (seed * 7) % 40 &&
      settings.GetValue(SETTING_FILTER_TYPE) == seed % 5 &&
      settings.GetValue(SETTING_FILTER_RESONANCE) == (seed * 3) % 16 &&
      settings.GetValue(SETTING_DRIVE) == (seed * 5) % 16 &&
      settings.GetValue(SETTING_ASYM_MODE) == seed % 9 &&
      settings.GetValue(SETTING_QUANTIZER_SCALE) == (seed * 11) % 49 &&
      settings.GetValue(SETTING_ENV_JITTER) == (seed * 13) % 16;
}

// Feeds a CV for some blocks; returns the last slot Poll loaded.
int Feed(int16_t cv, int blocks, int* loads) {
  int loaded = kNoPreset;
  for (int i = 0; i < blocks; ++i) {
    int slot = presets.Poll(cv);
    if (slot != kNoPreset) {
      loaded = slot;
      ++*loads;
    }
  }
  return loaded;
}

int main() {
  memset(preset_test_flash, 0xff, kFlashSize);
  settings.Reset();
  settings.mutable_data()->fm_cv_offset = 2048;  // 0 V
  presets.Init();

  Check(presets.Next(-1, 1) == kNoPreset, "empty: no preset");
  Check(presets.FirstEmpty() == 0, "empty: first empty is 1");

  // 1 (slot 0): at 0 V, so without a CV. 6 (slot 5) and 71 (slot 70, the
  // second page) with CVs.
  SetVoice(1);
  Check(!presets.Save(0, 2050), "0 V saves without a CV");
  SetVoice(2);
  Check(presets.Save(5, 2500), "2500 saves with a CV");
  SetVoice(3);
  Check(presets.Save(70, 3000), "3000 saves with a CV");
  Check(erases == 0, "saving into empty slots needs no erase");
  Check(presets.used(0) && !presets.has_cv(0), "slot 0 without CV");
  Check(presets.has_cv(5) && presets.has_cv(70), "slots 5, 70 with CV");
  Check(presets.FirstEmpty() == 1, "first empty is 2");
  Check(presets.Next(0, 1) == 5 && presets.Next(5, 1) == 70 &&
        presets.Next(70, 1) == kNoPreset && presets.Next(70, -1) == 5,
        "Next walks the used slots");

  // Overwrite slot 5: page rewrite through the scratch, neighbours kept.
  SetVoice(4);
  Check(presets.Save(5, 2500), "overwrite with a CV");
  Check(erases == 2, "overwriting erases the scratch and the page");
  Check(!presets.used(4) && !presets.used(6), "neighbours still empty");
  presets.Load(0);
  Check(IsVoice(1), "slot 0 survived the rewrite");
  presets.Load(5);
  Check(IsVoice(4), "slot 5 holds the new voice");
  presets.Load(70);
  Check(IsVoice(3), "slot 70 (other page) untouched");

  // One CV, one preset: slot 6 saved near slot 5's CV takes it over; slot
  // 7 one "semitone" (34 codes) away does not.
  SetVoice(5);
  Check(presets.Save(6, 2510), "near 2500 saves with a CV");
  Check(!presets.has_cv(5) && presets.used(5), "slot 5 let go of its CV");
  Check(presets.has_cv(6), "slot 6 has it");
  SetVoice(6);
  Check(presets.Save(7, 2544), "34 codes away saves with a CV");
  Check(presets.has_cv(6) && presets.has_cv(7), "neighbouring CVs both kept");

  // Recall.
  presets.Init();
  SetVoice(9);
  int loads = 0;
  Check(Feed(2048, 20, &loads) == kNoPreset && IsVoice(9),
        "0 V loads nothing");
  Check(Feed(3000, 4, &loads) == kNoPreset, "not yet settled: the jump + 3 blocks");
  Check(Feed(3000, 1, &loads) == 70 && IsVoice(3), "settled after the jump + 4 blocks (1 ms): 71 loads");
  SetVoice(9);  // a tweak on top
  for (int i = 0; i < 40; ++i) {
    Feed(3000 + (i & 3), 1, &loads);  // noise within the band
  }
  Check(IsVoice(9), "noise does not reload (the tweak stays)");
  Check(Feed(2513, 10, &loads) == 6 && IsVoice(5), "2513 loads 7 (slot 6)");
  Check(Feed(2540, 10, &loads) == 7 && IsVoice(6), "2540 loads 8 (slot 7)");
  Check(Feed(2800, 10, &loads) == kNoPreset && IsVoice(6),
        "between presets: nothing");
  Check(Feed(2544, 10, &loads) == 7, "back to 2544: reloads 8");
  // A slow ramp passes through: it loads what it settles near.
  loads = 0;
  for (int cv = 2544; cv <= 3010; cv += 2) {
    Feed(cv, 1, &loads);
  }
  Feed(3010, 10, &loads);
  Check(IsVoice(3), "a slow ramp ends on 71");

  // LOAD menu: audition, then cancel.
  SetVoice(8);
  presets.Backup();
  presets.Load(0);
  presets.Load(70);
  presets.Restore();
  Check(IsVoice(8), "cancel restores the sound before LOAD");
  // Brightness is not part of a preset.
  settings.SetValue(SETTING_BRIGHTNESS, 1);
  presets.Load(0);
  Check(settings.GetValue(SETTING_BRIGHTNESS) == 1, "brightness untouched");

  // Fill every slot, then overwrite each: all others kept every time.
  for (int s = 0; s < kNumPresets; ++s) {
    SetVoice(s);
    presets.Save(s, 2048);
  }
  for (int s = 0; s < kNumPresets; s += 7) {
    SetVoice(s + 100);
    presets.Save(s, 2048);
  }
  for (int s = 0; s < kNumPresets; ++s) {
    presets.Load(s);
    if (!IsVoice(s % 7 ? s : s + 100)) {
      printf("FAIL: slot %d after the overwrites\n", s);
      ++failures;
    }
  }
  int last = kNumPresets * sizeof(PresetRecord);
  bool tail_blank = true;
  for (uint32_t i = 2048 - 1024 + 1024 + last; i < kFlashSize; ++i) {
    tail_blank = tail_blank && preset_test_flash[i] == 0xff;
  }
  Check(tail_blank, "nothing written past slot 99");

  // Morph: idle, the amounts follow the menu at once; after Start they
  // glide in a straight line and land exactly on the preset after the MORF
  // time; switches are not involved.
  {
    PresetMorph m;
    Check(settings.GetValue(SETTING_MORPH_TIME) == 11, "MORF defaults to 5 s");
    settings.SetValue(SETTING_FILTER_RESONANCE, 2);
    settings.SetValue(SETTING_DRIVE, 15);
    m.Init();
    Check(m.value(MORPH_RESONANCE) == 2 << 8, "idle: follows the menu");
    settings.SetValue(SETTING_FILTER_RESONANCE, 14);
    settings.SetValue(SETTING_DRIVE, 0);
    m.Start();
    int32_t blocks = 5 * 4000;
    int32_t worst = 0;
    int32_t previous = m.value(MORPH_RESONANCE);
    bool monotonic = true;
    for (int32_t n = 1; n <= blocks; ++n) {
      m.Process();
      int32_t expected = (2 << 8) + (12 << 8) * n / blocks;
      int32_t d = m.value(MORPH_RESONANCE) - expected;
      if (d < 0) d = -d;
      if (d > worst) worst = d;
      monotonic = monotonic && m.value(MORPH_RESONANCE) >= previous &&
          m.value(MORPH_DRIVE) <= (15 << 8);
      previous = m.value(MORPH_RESONANCE);
      if (n == blocks / 2) {
        Check(m.value(MORPH_RESONANCE) > (7 << 8) &&
              m.value(MORPH_RESONANCE) < (9 << 8), "halfway is halfway");
      }
    }
    printf("morph: largest distance from the straight line %d / 3840\n",
           worst);
    Check(worst <= 2, "morph runs in a straight line");
    Check(monotonic, "morph never turns back");
    Check(m.value(MORPH_RESONANCE) == 14 << 8 && m.value(MORPH_DRIVE) == 0,
          "morph lands exactly on the preset after 5 s");
    settings.SetValue(SETTING_MORPH_TIME, 0);
    settings.SetValue(SETTING_FILTER_RESONANCE, 3);
    m.Start();
    m.Process();
    Check(m.value(MORPH_RESONANCE) == 3 << 8, "MORF OFF: at once");
  }

  printf("%d erases\n", erases);
  failures += errors;
  printf(failures ? "%d failures\n" : "all checks passed\n", failures);
  return failures ? 1 : 0;
}
