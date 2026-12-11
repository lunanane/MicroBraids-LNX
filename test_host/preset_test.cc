// Host check of the preset format (braids/preset_pack.h): every setting's
// maximum fits its width, the widths fit the record, and packing then
// unpacking gives back every value.
//
// Build (MSVC): cl /I. test_host/preset_test.cc braids/resources.cc

#include <cstdio>
#include <cstdlib>

#include "braids/filter.h"
#include "braids/preset_pack.h"
#include "braids/settings.h"

using namespace braids;

int main() {
  // Each setting's maximum, as in Settings::metadata_ (settings.cc).
  uint8_t max_value[SETTING_LAST_EDITABLE_SETTING + 1] = { 0 };
  max_value[SETTING_OSCILLATOR_SHAPE] = MACRO_OSC_SHAPE_LAST - 2;
  max_value[SETTING_RESOLUTION] = RESOLUTION_LAST - 1;
  max_value[SETTING_SAMPLE_RATE] = SAMPLE_RATE_LAST - 1;
  max_value[SETTING_AD_TIMBRE] = 15;
  max_value[SETTING_TRIG_SOURCE] = 1;
  max_value[SETTING_TRIG_DELAY] = 6;
  max_value[SETTING_META_MODULATION] = 1;
  max_value[SETTING_PITCH_RANGE] = 3;
  max_value[SETTING_PITCH_OCTAVE] = 4;
  max_value[SETTING_QUANTIZER_SCALE] = 48;
  max_value[SETTING_VCO_FLATTEN] = 1;
  max_value[SETTING_ENV_ASYM] = 15;
  max_value[SETTING_SIGNATURE] = 4;
  max_value[SETTING_BRIGHTNESS] = 0;  // not stored
  max_value[SETTING_FILTER_TYPE] = FILTER_LAST - 1;
  max_value[SETTING_FILTER_RESONANCE] = 15;
  max_value[SETTING_AD_FM] = 15;
  max_value[SETTING_AD_COLOR] = 15;
  max_value[SETTING_AD_VCA] = 15;
  max_value[SETTING_QUANTIZER_ROOT] = 11;
  max_value[SETTING_ENV_JITTER] = 15;
  max_value[SETTING_COLOR_PATH] = COLOR_PATH_LAST - 1;
  max_value[SETTING_DRIVE] = 15;
  max_value[SETTING_SUB] = 15;
  max_value[SETTING_ASYM_MODE] = ASYM_MODE_LAST - 1;
  max_value[SETTING_MORPH_TIME] = 0;  // not stored
  max_value[SETTING_ENV_TYPE] = ENV_TYPE_LAST - 1;

  int failures = 0;
  if (kPresetNumSettings != SETTING_LAST_EDITABLE_SETTING + 1) {
    printf("FAIL: %d widths for %d settings\n",
           kPresetNumSettings, SETTING_LAST_EDITABLE_SETTING + 1);
    return 1;
  }
  int total_bits = 0;
  for (int i = 0; i < kPresetNumSettings; ++i) {
    total_bits += kPresetBits[i];
    if (max_value[i] >= (1 << kPresetBits[i]) && kPresetBits[i]) {
      printf("FAIL: setting %d: maximum %d needs more than %d bits\n",
             i, max_value[i], kPresetBits[i]);
      ++failures;
    }
  }
  if (total_bits > kPresetPackedBytes * 8) {
    printf("FAIL: %d bits do not fit %d bytes\n", total_bits,
           kPresetPackedBytes);
    ++failures;
  }
  printf("%d bits of %d\n", total_bits, kPresetPackedBytes * 8);

  // Round trip: the extremes, then random values within the widths.
  srand(1);
  for (int trial = 0; trial < 10002; ++trial) {
    uint8_t values[kPresetNumSettings], back[kPresetNumSettings];
    for (int i = 0; i < kPresetNumSettings; ++i) {
      uint8_t top = (1 << kPresetBits[i]) - 1;
      values[i] = trial == 0 ? 0 : trial == 1 ? top : rand() & top;
    }
    uint8_t packed[kPresetPackedBytes];
    PackPreset(values, packed);
    UnpackPreset(packed, back);
    for (int i = 0; i < kPresetNumSettings; ++i) {
      if (back[i] != values[i]) {
        if (failures < 10) {
          printf("FAIL: trial %d setting %d: %d came back as %d\n",
                 trial, i, values[i], back[i]);
        }
        ++failures;
      }
    }
  }
  printf(failures ? "%d failures\n" : "all checks passed\n", failures);
  return failures ? 1 : 0;
}
