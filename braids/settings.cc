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
//
// -----------------------------------------------------------------------------
//
// Settings

#include "braids/settings.h"

#include <cstring>

#include "braids/filter.h"
#include "stmlib/system/storage.h"
#include "stmlib/utils/murmurhash3.h"

namespace braids {

using namespace stmlib;

const SettingsData kInitSettings = {
  MACRO_OSC_SHAPE_CSAW,
  
  RESOLUTION_16_BIT,
  SAMPLE_RATE_96K,
  
  0,  // AD->filter cutoff (->timbre when the filter is off)
  false,  // Trig source
  1,  // Trig delay
  false,  // Meta modulation
  
  PITCH_RANGE_EXTERNAL,
  2,
  0,  // Quantizer is off
  false,
  false,
  false,
  
  2,  // Brightness
  0,  // Filter type: LP12
  5,  // Filter resonance
  0,  // AD->FM
  0,  // AD->COLOR
  0,  // AD->VCA
  0,  // Quantizer root
  
  50,
  15401,
  2048,
  
  { 0, 0 },
  { 32768, 32768 },
  "GREETINGS FROM MUTABLE INSTRUMENTS *EDIT ME*",
  ENV_MORPH,
  0,  // Morph time: the default (stored XOR kMorphTimeDefault)
  ASYM_MODE_LAG,
  0,  // Drive
  0,  // Sub
  COLOR_PATH_LINE,
  6,  // Envelope jitter depth
};

// The stored block must keep its size: see SettingsData.
typedef char SettingsDataSizeCheck[sizeof(SettingsData) == 96 ? 1 : -1];

Storage<0x8020000, 4> storage;

void Settings::Init() {
  if (!storage.ParsimoniousLoad(&data_, &version_token_)) {
    Reset();
  }
  // Older firmware allowed a longer marquee: its last characters are now
  // the drive, sub, color path and jitter bytes. A byte that held a
  // character starts at 0 instead of being clipped to the maximum.
  if (data_.color_path >= COLOR_PATH_LAST) {
    data_.color_path = COLOR_PATH_LINE;
  }
  if (data_.asym_mode >= ASYM_MODE_LAST) {
    data_.asym_mode = ASYM_MODE_LAG;
  }
  if (data_.env_type >= ENV_TYPE_LAST) {
    data_.env_type = ENV_MORPH;
  }
  if (data_.drive > 15) {
    data_.drive = 0;
  }
  if (data_.sub > 15) {
    data_.sub = 0;
  }
  data_.marquee_text[kMaxMarqueeLength] = '\0';
  // A value out of range (a byte that meant something else in an older
  // firmware) is clipped into range instead of triggering a full reset,
  // which would also throw away the calibration.
  for (int32_t i = 0; i <= SETTING_LAST_EDITABLE_SETTING; ++i) {
    const Setting setting = static_cast<Setting>(i);
    SetValue(setting, metadata(setting).Clip(GetValue(setting)));
  }
  bool settings_within_range = data_.magic_byte == 'M';
  for (int i = 0; i < 2; ++i) {
    settings_within_range = settings_within_range && \
        data_.parameter_cv_scale[i] > 16384;
    settings_within_range = settings_within_range && \
        data_.parameter_cv_offset[i] < 8000;
    settings_within_range = settings_within_range && \
        data_.parameter_cv_offset[i] > -8000;
  }
  if (!settings_within_range) {
    Reset();
  }
  CheckPaques();
}

void Settings::Reset() {
  memcpy(&data_, &kInitSettings, sizeof(SettingsData));
  data_.magic_byte = 'M';
}

void Settings::Save() {
  data_.magic_byte = 'M';
  storage.ParsimoniousSave(data_, &version_token_);
  CheckPaques();
}

void Settings::CheckPaques() {
  // The marquee "49" plays the hidden model (no strcmp: it costs 440 bytes).
  paques_ = data_.marquee_text[0] == '4' && data_.marquee_text[1] == '9' &&
      data_.marquee_text[2] == '\0';
}

const char* const boolean_values[] = { "OFF ", "ON " };
const char* const intensity_values[] = {
    "OFF ",
    "   1",
    "   2",
    "   3",
    "FULL" };

const char* const zero_to_fifteen_values[] = {
    "   0",
    "   1",
    "   2",
    "   3",
    "   4",
    "   5",
    "   6",
    "   7",
    "   8",
    "   9",
    "  10",
    "  11",
    "  12",
    "  13",
    "  14",
    "  15"};

const char* const algo_values[] = {
    "CSAW",
    "^\x88\x8D_",
    "\x88\x8A\x8C\x8D",
    "FOLD",
    "\x8E\x8E\x8E\x8E",
    "SUB\x8C",
    "SUB\x88",
    "SYN\x8C",
    "SYN\x88",
    "\x88\x88x3",
    "\x8C_x3",
    "/\\x3",
    "SIx3",
    "RING",
    "\x88\x89\x88\x89",
    "\x88\x88\x8E\x8E",
    "TOY*",
    "ZLPF",
    "ZPKF",
    "ZBPF",
    "ZHPF",
    "VOSM",
    "VOWL",
    "VFOF",
    "HARM",
    "FM  ",
    "FBFM",
    "WTFM",
    "PLUK",
    "BOWD",
    "BLOW",
    "FLUT",
    "BELL",
    "DRUM",
    "KICK",
    "CYMB",
    "SNAR",
    "WTBL",
    "WMAP",
    "WLIN",
    "WTx4",
    "NOIS",
    "TWNQ",
    "CLKN",
    "CLOU",
    "PRTC",
    "QPSK",
    // "NAME" // For your algorithm
};

const char* const bits_values[] = {
    "2BIT",
    "3BIT",
    "4BIT",
    "6BIT",
    "8BIT",
    "12B",
    "16B " };
    
const char* const rates_values[] = {
    "4KHZ",
    "8KHZ",
    "16K ",
    "24K ",
    "32K ",
    "48K ",
    "96K " };
    
const char* const quantization_values[] = {
    "SEMI",  // index 0: "off" now also snaps to semitones
    "SEMI",
    "IONI",
    "DORI",
    "PHRY",
    "LYDI",
    "MIXO",
    "AEOL",
    "LOCR",
    "BLU+",
    "BLU-",
    "PEN+",
    "PEN-",
    "FOLK",
    "JAPA",
    "GAME",
    "GYPS",
    "ARAB",
    "FLAM",
    "WHOL",
    "PYTH",
    "EB/4",
    "E /4",
    "EA/4",
    "BHAI",
    "GUNA",
    "MARW",
    "SHRI",
    "PURV",
    "BILA",
    "YAMA",
    "KAFI",
    "BHIM",
    "DARB",
    "RAGE",
    "KHAM",
    "MIMA",
    "PARA",
    "RANG",
    "GANG",
    "KAME",
    "PAKA",
    "NATB",
    "KAUN",
    "BAIR",
    "BTOD",
    "CHAN",
    "KTOD",
    "JOGE" };

// ENV: the envelope slots (envelope_shapes.h).
const char* const env_type_values[] = {
    "MRPH", "PNCH", "STAK", "CLAP", "BNCE", "GHST", "BLOM", "GATE",
    "BELL", "HUMP", "SWEL", "STRS", "VIBE", "LOOP", "RAND", "GLTC" };

const char* const asym_mode_values[] = {
    "LAG ",
    "SPLT",
    "WOBL",
    "SLOW",
    "FLUT",
    "FOLD",
    "STEP",
    "INVR",
    "BALL",
};

// MORF: how long a preset recalled by CV takes to glide in.
const char* const morph_time_values[] = {
    "OFF ", ".1s ", ".2s ", ".3s ", ".5s ", ".7s ", " 1s ", "1.5s",
    " 2s ", " 3s ", " 4s ", " 5s ", " 6s ", " 7s ", " 8s ", "10s " };

const char* const color_path_values[] = {
    "LINE",
    "MIRR",
    "SERP",
    "ANTI",
};

const char* const filter_type_values[] = {
    "LP12",
    "LP24",
    "BP12",
    "HP12",
    "OFF " };

const char* const trig_source_values[] = { "EXT.", "AUTO" };

const char* const pitch_range_values[] = {
    "EXT.",
    "FREE",
    "XTND",
    "440 ",
    "LFO "
};

const char* const octave_values[] = { "-2", "-1", "0", "1", "2" };

const char* const trig_delay_values[] = {
    "NONE",
    "125u",
    "250u",
    "500u",
    "1ms ",
    "2ms ",
    "4ms "
};

const char* const brightness_values[] = {
    "\xff   ",
    "\xff\xff  ",
    "\xff\xff\xff\xff",
};

const char* const note_values[] = {
    "C",
    "Db",
    "D",
    "Eb",
    "E",
    "F",
    "Gb",
    "G",
    "Ab",
    "A",
    "Bb",
    "B",
};

/* static */
const SettingMetadata Settings::metadata_[] = {
  { 0, MACRO_OSC_SHAPE_LAST - 2, "WAVE", algo_values },
  { 0, RESOLUTION_LAST - 1, "BITS", bits_values },
  { 0, SAMPLE_RATE_LAST - 1, "RATE", rates_values },
  { 0, 15, "\x8F""FLT", zero_to_fifteen_values },
  { 0, 1, "TSRC", trig_source_values },
  { 0, 6, "TDLY", trig_delay_values },
  { 0, 1, "META", boolean_values },
  { 0, 3, "RANG", pitch_range_values },
  { 0, 4, "OCTV", octave_values },
  { 0, 48, "QNTZ", quantization_values },
  { 0, 1, "FLAT", boolean_values },
  { 0, 15, "ASYM", zero_to_fifteen_values },
  { 0, 4, "SIGN", intensity_values },
  { 0, 2, "BRIG", brightness_values },
  { 0, FILTER_LAST - 1, "FILT", filter_type_values },
  { 0, 15, "RESO", zero_to_fifteen_values },
  { 0, 15, "\x8F""FM ", zero_to_fifteen_values },
  { 0, 15, "\x8F""COL", zero_to_fifteen_values },
  { 0, 15, "\x8F""VCA", zero_to_fifteen_values },
  { 0, 11, "ROOT", note_values },
  { 0, 15, "JITR", zero_to_fifteen_values },
  { 0, COLOR_PATH_LAST - 1, "PATH", color_path_values },
  { 0, 15, "DRIV", zero_to_fifteen_values },
  { 0, 15, "SUB ", zero_to_fifteen_values },
  { 0, ASYM_MODE_LAST - 1, "AMOD", asym_mode_values },
  { 0, 15, "MORF", morph_time_values },
  { 0, ENV_TYPE_LAST - 1, "ENV ", env_type_values },
  { 0, 0, "LOAD", NULL },  // voice presets (preset.h)
  { 0, 0, "SAVE", NULL },
  { 0, 0, "CAL.", NULL },
  { 0, 0, "ZERO", NULL },  // COARSE fully down = C (long press)
  { 0, 0, "    ", NULL },  // Placeholder for CV tester
  { 0, 0, "    ", NULL },  // Placeholder for marquee
  { 0, 0, "LN15", NULL },  // Version string: MicroBraids-LNX step 15
};

/* static */
const Setting Settings::settings_order_[] = {
  // The playing settings first: the envelope's depths and shape, then the
  // presets. Attack and decay are set by the FINE knob (envelope morph).
  SETTING_OSCILLATOR_SHAPE,
  SETTING_AD_TIMBRE,
  SETTING_FILTER_RESONANCE,
  SETTING_AD_FM,
  SETTING_AD_COLOR,
  SETTING_AD_VCA,
  SETTING_DRIVE,
  SETTING_SUB,
  SETTING_ENV_TYPE,
  SETTING_ENV_ASYM,
  SETTING_ENV_JITTER,
  SETTING_ASYM_MODE,
  SETTING_PRESET_SAVE,
  SETTING_PRESET_LOAD,
  SETTING_MORPH_TIME,
  SETTING_META_MODULATION,
  SETTING_FILTER_TYPE,
  SETTING_COLOR_PATH,
  SETTING_RESOLUTION,
  SETTING_SAMPLE_RATE,
  SETTING_TRIG_SOURCE,
  SETTING_TRIG_DELAY,
  SETTING_PITCH_RANGE,
  SETTING_PITCH_OCTAVE,
  SETTING_QUANTIZER_SCALE,
  SETTING_QUANTIZER_ROOT,
  SETTING_VCO_FLATTEN,
  SETTING_SIGNATURE,
  SETTING_BRIGHTNESS,
  SETTING_CALIBRATION,
  SETTING_COARSE_ZERO,
  SETTING_CV_TESTER,
  SETTING_MARQUEE,
  SETTING_VERSION,
};

/* static */
const int16_t Settings::num_menu_entries_ =
    sizeof(settings_order_) / sizeof(Setting);

/* extern */
Settings settings;

}  // namespace braids
