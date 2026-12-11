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

#include <stm32f10x_conf.h>

#include <algorithm>

#include "stmlib/utils/dsp.h"
#include "stmlib/utils/ring_buffer.h"
#include "stmlib/system/system_clock.h"
#include "stmlib/system/uid.h"

#include "braids/drivers/adc.h"
#include "braids/drivers/dac.h"
#include "braids/drivers/debug_pin.h"
#include "braids/drivers/gate_input.h"
#include "braids/drivers/internal_adc.h"
#include "braids/drivers/system.h"
#include "braids/envelope.h"
#include "braids/envelope_shapes.h"
#include "braids/envelope_morph.h"
#include "braids/asym.h"
#include "braids/param_window.h"
#include "braids/filter.h"
#include "braids/macro_oscillator.h"
#include "braids/preset.h"
#include "braids/preset_morph.h"
#include "braids/quantizer.h"
#include "braids/signature_waveshaper.h"
#include "braids/ui.h"

#include "braids/quantizer_scales.h"

// #define PROFILE_RENDER 1

using namespace braids;
using namespace std;
using namespace stmlib;


// Six blocks (1.5 ms): the render can run up to 1.25 ms ahead, which absorbs
// a heavy block (a strike, LP24 on a dense model) that four could not.
const size_t kNumBlocks = 6;
const size_t kBlockSize = 24;

MacroOscillator osc;
AnalogOscillator sub_osc;  // menu SUB: a sine one octave down
Envelope envelope;  // ENV MRPH: the nine states on FINE
EnvelopeShapes env_shapes;  // the other ENV slots
Filter filter;
Adc adc;
Dac dac;
DebugPin debug_pin;
GateInput gate_input;
InternalAdc internal_adc;
Quantizer quantizer;
SignatureWaveshaper ws;
System sys;
Ui ui;

uint8_t current_scale = 0xff;
size_t current_sample;
volatile size_t playback_block;
volatile size_t render_block;
int16_t audio_samples[kNumBlocks][kBlockSize];
uint8_t sync_samples[kNumBlocks][kBlockSize];

// The amounts as the sound hears them: they glide when the CV recalls a
// preset (MORF), otherwise they are the menu's. 0..3840 = 0..15.
PresetMorph preset_morph;

bool trigger_detected_flag;
volatile bool trigger_flag;
uint16_t trigger_delay;

#ifdef PROFILE_LOAD
volatile uint32_t profile_dropouts;
#endif  // PROFILE_LOAD

extern "C" {
  
void HardFault_Handler(void) { while (1); }
void MemManage_Handler(void) { while (1); }
void BusFault_Handler(void) { while (1); }
void UsageFault_Handler(void) { while (1); }
void NMI_Handler(void) { }
void SVC_Handler(void) { }
void DebugMon_Handler(void) { }
void PendSV_Handler(void) { }

}

extern "C" {

void SysTick_Handler() {
  ui.Poll();
}

void TIM1_UP_IRQHandler(void) {
  if (!(TIM1->SR & TIM_IT_Update)) {
    return;
  }
  TIM1->SR = (uint16_t)~TIM_IT_Update;
  
  dac.Write(-audio_samples[playback_block][current_sample] + 32768);

  bool trigger_detected = gate_input.raised();
  sync_samples[playback_block][current_sample] = trigger_detected;
  trigger_detected_flag = trigger_detected_flag | trigger_detected;
  
  current_sample = current_sample + 1;
  if (current_sample >= kBlockSize) {
    current_sample = 0;
    playback_block = (playback_block + 1) % kNumBlocks;
#ifdef PROFILE_LOAD
    // The block about to play is the one being rendered (or not even
    // started): the render fell behind and this block will glitch.
    if (playback_block == render_block) {
      ++profile_dropouts;
    }
#endif  // PROFILE_LOAD
  }
  
  bool adc_scan_cycle_complete = adc.PipelinedScan();
  if (adc_scan_cycle_complete) {
    ui.UpdateCv(adc.channel(0), adc.channel(1), adc.channel(2), adc.channel(3));
    if (trigger_detected_flag) {
      trigger_delay = settings.trig_delay()
          ? (1 << settings.trig_delay()) : 0;
      ++trigger_delay;
      trigger_detected_flag = false;
    }
    if (trigger_delay) {
      --trigger_delay;
      if (trigger_delay == 0) {
        trigger_flag = true;
      }
    }
  }
}

}

#ifdef PROFILE_LOAD
// Cycle budget of one block: the TIM1 interrupt plays one sample every
// F_CPU / 96000 cycles, so a block of kBlockSize samples must be rendered in
// at most F_CPU / 96000 * kBlockSize cycles (18000 at 72 MHz). Interrupts
// that fire during the render are counted too, which is what we want: they
// eat into the same budget.
// The display shows the average over 1000 blocks (1/4 s): that is what
// decides whether the audio keeps up, since the 4-block buffer absorbs a
// single slow block (PLUK's strike, for one). The highest average since the
// shape was selected is held.
const uint32_t kBlockBudget = F_CPU / 96000 * kBlockSize;
const uint32_t kProfileBlocks = 1000;
uint32_t profile_sum;
uint32_t profile_count;
uint32_t profile_peak;
uint32_t profile_dropouts_seen;
MacroOscillatorShape profile_shape;

// The CMSIS version in stmlib predates the DWT struct: raw registers.
#define PROFILE_DEMCR (*(volatile uint32_t*)0xE000EDFC)
#define PROFILE_DWT_CTRL (*(volatile uint32_t*)0xE0001000)
#define PROFILE_DWT_CYCCNT (*(volatile uint32_t*)0xE0001004)

void ProfileInit() {
  PROFILE_DEMCR |= 1 << 24;  // TRCENA
  PROFILE_DWT_CYCCNT = 0;
  PROFILE_DWT_CTRL |= 1;  // CYCCNTENA
}
#endif  // PROFILE_LOAD

// The functions outside the audio path are built for size (flash is short).
#define COLD __attribute__((optimize("Os")))

COLD void Init() {
  sys.Init(F_CPU / 96000 - 1, true);
  settings.Init();
  presets.Init();
  preset_morph.Init();
  ui.Init();
  system_clock.Init();
  adc.Init(false);
  gate_input.Init();
#ifdef PROFILE_RENDER
  debug_pin.Init();
#endif
  dac.Init();
  osc.Init();
  quantizer.Init();
  internal_adc.Init();
  
  for (size_t i = 0; i < kNumBlocks; ++i) {
    fill(&audio_samples[i][0], &audio_samples[i][kBlockSize], 0);
    fill(&sync_samples[i][0], &sync_samples[i][kBlockSize], 0);
  }
  playback_block = kNumBlocks / 2;
  render_block = 0;
  current_sample = 0;
  
  envelope.Init();
  env_shapes.Init();
  sub_osc.Init();
  sub_osc.set_shape(OSC_SHAPE_SINE);
  filter.Init();
  ws.Init(GetUniqueId(1));
#ifdef PROFILE_LOAD
  ProfileInit();
#endif  // PROFILE_LOAD
  sys.StartTimers();
}

const uint16_t bit_reduction_masks[] = {
    0xc000,
    0xe000,
    0xf000,
    0xf800,
    0xff00,
    0xfff0,
    0xffff };

const uint16_t decimation_factors[] = { 24, 12, 6, 4, 3, 2, 1 };


// ASYM (amount) and AMOD (mode): how the envelope reaches the VCA and the
// filter, see asym.h.
AsymShaper asym_shaper;

// Soft clipper on the int16 scale: y = x - 4/27 x^3 (with 1.0 = full
// scale), unity gain for small signals, reaching full scale at 1.5 times
// full scale and flat beyond.
inline int16_t SoftClip(int32_t x) {
  if (x >= 49151) {
    return 32767;
  } else if (x <= -49151) {
    return -32767;
  }
  uint32_t a = x >= 0 ? x : -x;
  uint32_t a2 = (a * a) >> 15;
  uint32_t a3 = (a2 * a) >> 15;
  int32_t correction = (a3 * 4855) >> 15;  // 4/27 in Q15
  return x >= 0 ? x - correction : x + correction;
}

// DRIV 1..15: gain 2^(d/5) before the filter, +1.2 dB to +18 dB, into the
// soft clipper: thicker, compressed and louder; the filter then smooths
// the added harmonics. Q12.
const uint16_t kDriveGain[16] = {
  4096, 4705, 5405, 6208, 7131, 8192, 9410, 10809,
  12417, 14263, 16384, 18820, 21619, 24834, 28526, 32767 };

// With the filter on, each model's TIMBRE and COLOR are squeezed into the
// window where its fundamental holds (param_window.h): no model thins out
// like a highpass at the top of the COLOR path.
inline uint16_t ParamWindow(uint16_t value, uint8_t lo, uint8_t hi) {
  return (lo << 7) + ((value * (hi - lo + 1)) >> 8);
}

// VCA gain from the envelope: depth 0 = VCA off, 15 = follows the envelope
// fully (closed between notes); the envelope comes through AMOD/ASYM.
int32_t VcaGain(uint32_t envelope) {
  int32_t depth = preset_morph.value(MORPH_VCA_DEPTH);
  if (depth == 0) {
    return 65535;
  }
  // Lower depths keep part of the sound always open.
  return 65535 - (((65535 - static_cast<int32_t>(envelope)) * depth) / 3840);
}

// With the filter on, the COLOR knob walks a path through the oscillator's
// TIMBRE x COLOR plane (TIMBRE is the filter cutoff now). One knob can only
// trace a line, so the menu entry PATH picks which line:
//   LINE  timbre leads, color follows: the bottom of the knob is the
//         plainest sound, first timbre opens while color dips, then color
//         catches up, and the top is both at full.
//   MIRR  the same with the roles swapped: color leads, timbre follows.
//   SERP  serpentine: color rises steadily while timbre sweeps up, down, up
//         and down, so the knob passes near most combinations (low timbre
//         with high color too); the sound gets brighter and darker in turn.
//   ANTI  the other diagonal: from full timbre with low color to low timbre
//         with full color, the corners LINE never reaches.
// Each path is 5 points, the knob walks them in 4 equal segments.
const int16_t kColorPaths[COLOR_PATH_LAST][5][2] = {
  // timbre, color
  { { 0, 8192 }, { 14000, 6000 }, { 22000, 16384 }, { 27000, 28000 },
    { 32767, 32767 } },
  { { 8192, 0 }, { 6000, 14000 }, { 16384, 22000 }, { 28000, 27000 },
    { 32767, 32767 } },
  { { 0, 0 }, { 32767, 8192 }, { 0, 16384 }, { 32767, 24576 },
    { 0, 32767 } },
  { { 32767, 0 }, { 26000, 10000 }, { 16384, 16384 }, { 6000, 24000 },
    { 0, 32767 } },
};

void ColorPath(int32_t position, uint16_t* parameters) {
  int32_t path = settings.color_path();
  CONSTRAIN(position, 0, 32767);
  int32_t segment = position >> 13;  // 0..3
  int32_t frac = position & 8191;
  for (int i = 0; i < 2; ++i) {
    int32_t a = kColorPaths[path][segment][i];
    int32_t b = kColorPaths[path][segment + 1][i];
    parameters[i] = a + ((b - a) * frac >> 13);
  }
}

// Filter cutoff, in 1/128 semitones. The TIMBRE knob (plus its jack through
// the small attenuverter next to it) spans 20 Hz to 13 kHz; the envelope
// adds up to 8 octaves (envelope -> FLT setting) and the cutoff follows the
// played note at half rate around middle C.
int32_t FilterCutoff(int32_t knob, uint32_t envelope, int32_t pitch,
                     bool smooth) {
  static int32_t knob_lp = 0;
  CONSTRAIN(knob, 0, 32767);
  if (smooth) {
    knob_lp += (knob - knob_lp) >> 3;  // trims ADC noise, ~2 ms
  }
  int32_t k = smooth ? knob_lp : knob;
  int32_t note = 1984 + (k * 225 >> 9);  // 15.5 .. 128 semitones
  note += (static_cast<int32_t>(envelope) *
      preset_morph.value(MORPH_FILTER_DEPTH) >> 8) * 819 >> 16;
  note += (pitch - (60 << 7)) >> 1;
  return note;
}

// The envelope drawn on the display as a 5-point line plot, at 3 ms,
// 40 ms, 0.2 s, 0.6 s and 1.5 s (log time, so length shows as well as shape),
// each point at one of three heights. Glyphs 0xA1 + 3 * left + right.
COLD void EnvelopePlot(char* text, int32_t fine) {
  // MRPH: at 3 ms, 40 ms, 0.2 s, 0.6 s, 1.5 s. The other slots: at T/32,
  // T/4, T/2, T and 2 T, T set by FINE.
  static const uint16_t kTimes[5] = { 12, 160, 800, 2400, 6000 };
  static const uint8_t kFractions[5] = { 1, 8, 16, 32, 64 };  // in T/32
  EnvelopeType type = settings.env_type();
  uint32_t t = EnvelopeTime(fine);
  uint8_t level[5];
  for (int i = 0; i < 5; ++i) {
    uint16_t v = type == ENV_MORPH ? envelope.Preview(kTimes[i])
        : env_shapes.Preview(t * kFractions[i] >> 5, t);
    level[i] = v > 39321 ? 2 : (v > 9830 ? 1 : 0);  // 60%, 15%
  }
  for (int i = 0; i < 4; ++i) {
    text[i] = '\xA1' + 3 * level[i] + level[i + 1];
  }
}

// Filter cutoff in Hz, as 4 characters: "  85", " 440", "1k25", "13k3".
COLD void CutoffText(int32_t note, char* text) {
  // C-1 .. B-1 (MIDI 0..11) in 1/16 Hz.
  static const uint16_t kOctaveZero[12] = {
    131, 139, 147, 156, 165, 175, 185, 196, 208, 220, 233, 247 };
  CONSTRAIN(note, 0, (128 << 7) - 1);
  int32_t n = (note + 64) >> 7;
  uint32_t hz = (static_cast<uint32_t>(kOctaveZero[n % 12]) << (n / 12)) >> 4;
  if (hz < 1000) {
    text[0] = ' ';
    text[1] = hz >= 100 ? '0' + hz / 100 : ' ';
    text[2] = hz >= 10 ? '0' + (hz / 10) % 10 : ' ';
    text[3] = '0' + hz % 10;
  } else if (hz < 10000) {
    text[0] = '0' + hz / 1000;
    text[1] = 'k';
    text[2] = '0' + (hz / 100) % 10;
    text[3] = '0' + (hz / 10) % 10;
  } else {
    text[0] = '0' + hz / 10000;
    text[1] = '0' + (hz / 1000) % 10;
    text[2] = 'k';
    text[3] = '0' + (hz / 100) % 10;
  }
}

// The played note, as on the ROOT setting plus the octave: "C3", "Db3"
// (MIDI 60 is C3 here, as in the calibration).
COLD void NoteText(int32_t pitch, char* text) {
  static const char kNames[] = "C DbD EbE F GbG AbA BbB ";
  int32_t n = (pitch + 64) >> 7;
  if (n < 0) {
    n = 0;
  }
  int32_t octave = n / 12 - 2;
  int32_t i = 0;
  text[i++] = kNames[(n % 12) * 2];
  if (kNames[(n % 12) * 2 + 1] != ' ') {
    text[i++] = kNames[(n % 12) * 2 + 1];
  }
  if (octave < 0) {
    text[i++] = '-';
    octave = -octave;
  }
  text[i++] = '0' + octave;
  while (i < 4) {
    text[i++] = ' ';
  }
}

// Shows a readout on the display when FINE (envelope), the TIMBRE knob
// (cutoff) or the played note changes.
void UpdateInfoDisplay(int32_t fine, int32_t knob, int32_t note_pitch,
                       FilterType filter_type) {
  static bool initialized = false;
  static int32_t shown_fine;
  static int32_t shown_knob;
  static int32_t shown_note;
  int32_t note = (note_pitch + 64) >> 7;
  if (!initialized) {
    shown_fine = fine;
    shown_knob = knob;
    shown_note = note;
    initialized = true;
    return;
  }
  char text[4];
  if (fine - shown_fine > 1024 || shown_fine - fine > 1024) {
    shown_fine = fine;
    EnvelopePlot(text, fine);
    ui.ShowInfo(text);
  } else if (filter_type != FILTER_OFF &&
             (knob - shown_knob > 384 || shown_knob - knob > 384)) {
    shown_knob = knob;
    CutoffText(FilterCutoff(knob, 0, note_pitch, false), text);
    ui.ShowInfo(text);
  } else if (note != shown_note) {
    shown_note = note;
    NoteText(note_pitch, text);
    ui.ShowInfo(text);
  }
}

void RenderBlock() {
  static int16_t previous_pitch = 0;
  static int16_t previous_shape = 0;
  static uint16_t gain_lp;

#ifdef PROFILE_RENDER
  debug_pin.High();
#endif
#ifdef PROFILE_LOAD
  uint32_t profile_start = PROFILE_DWT_CYCCNT;
#endif  // PROFILE_LOAD
  // Preset recall: the FM jack's CV, once it settles near the CV a preset
  // was saved with, loads that preset. With META on the jack belongs to the
  // shape; while LOAD or SAVE is open, recall waits (see Ui::preset_mode).
  if (!settings.meta_modulation() && !ui.preset_mode()) {
    int16_t slot = presets.Poll(adc.channel(3));
    if (slot != kNoPreset) {
      preset_morph.Start();
      char text[kDisplayWidth + 1];
      Presets::Format('P', ' ', slot, text);
      ui.ShowInfo(text);
    }
  } else {
    preset_morph.Stop();
  }
  preset_morph.Process();
  // FINE knob: morphs attack, decay and their curves (envelope_morph.h).
  // It no longer touches the pitch.
  int32_t fine = internal_adc.value() + 32768;
  CONSTRAIN(fine, 0, 65535);
  EnvelopeMorph morph;
  ComputeEnvelopeMorph(fine, &morph);
  // JITR depth 0..15, weighted by where FINE sits between two states.
  uint32_t jitter = (preset_morph.value(MORPH_JITTER) * 4369 >> 8) *
      morph.jitter_zone >> 8;
  // ENV: MRPH is the morph above; the other slots are shapes with their
  // time scale T on FINE (envelope_shapes.h). A new slot is built at once,
  // for the display's preview.
  EnvelopeType env_type = settings.env_type();
  static EnvelopeType built_type = ENV_MORPH;
  if (env_type != built_type) {
    built_type = env_type;
    if (env_type != ENV_MORPH) {
      env_shapes.Build(env_type);
    }
  }
  uint32_t ad_value;
  if (env_type == ENV_MORPH) {
    envelope.UpdateMorph(
        morph.attack, morph.decay, morph.attack_curve, morph.decay_curve,
        morph.attack_s, morph.punch, jitter);
    ad_value = envelope.Render();
  } else {
    ad_value = env_shapes.Render(EnvelopeTime(fine));
  }
  uint16_t vca_env;
  uint16_t filter_env_16;
  asym_shaper.Process(
      ad_value, preset_morph.value(MORPH_ASYM), settings.asym_mode(),
      &vca_env, &filter_env_16);
  uint32_t filter_env = filter_env_16;
  
  if (ui.paques()) {
    osc.set_shape(MACRO_OSC_SHAPE_QUESTION_MARK);
  } else if (settings.meta_modulation()) {
    int16_t shape = adc.channel(3);
    shape -= settings.data().fm_cv_offset;
    if (shape > previous_shape + 2 || shape < previous_shape - 2) {
      previous_shape = shape;
    } else {
      shape = previous_shape;
    }
    shape = MACRO_OSC_SHAPE_LAST * shape >> 11;
    shape += settings.shape();
    if (shape >= MACRO_OSC_SHAPE_LAST_ACCESSIBLE_FROM_META) {
      shape = MACRO_OSC_SHAPE_LAST_ACCESSIBLE_FROM_META;
    } else if (shape <= 0) {
      shape = 0;
    }
    MacroOscillatorShape osc_shape = static_cast<MacroOscillatorShape>(shape);
    osc.set_shape(osc_shape);
    ui.set_meta_shape(osc_shape);
  } else {
    osc.set_shape(settings.shape());
  }
  
  // Set timbre and color: CV + internal modulation. With the filter on,
  // TIMBRE is the cutoff and COLOR (+ envelope -> COL) walks the color path;
  // with the filter off, both knobs work as on a stock Braids.
  FilterType filter_type = static_cast<FilterType>(
      settings.GetValue(SETTING_FILTER_TYPE));
  uint16_t parameters[2];
  if (filter_type != FILTER_OFF) {
    int32_t position = settings.adc_to_parameter(1, adc.channel(1));
    position += filter_env * preset_morph.value(MORPH_COLOR_DEPTH) >> 13;
    ColorPath(position, parameters);
    const uint8_t* window = kParamWindow[osc.shape()];
    parameters[0] = ParamWindow(parameters[0], window[0], window[1]);
    parameters[1] = ParamWindow(parameters[1], window[2], window[3]);
  } else {
    for (uint16_t i = 0; i < 2; ++i) {
      int32_t value = settings.adc_to_parameter(i, adc.channel(i));
      MorphAmount depth = i == 0 ? MORPH_FILTER_DEPTH : MORPH_COLOR_DEPTH;
      value += filter_env * preset_morph.value(depth) >> 13;
      CONSTRAIN(value, 0, 32767);
      parameters[i] = value;
    }
  }
  osc.set_parameters(parameters[0], parameters[1]);
  
  // Pitch is always snapped: V/OCT (+ the COARSE knob, summed in hardware)
  // goes through the quantizer, which is never off (scale "OFF" snaps to
  // semitones, see main()). Its hysteresis keeps a noisy reading from
  // flipping between two notes. Nothing after this may pull the pitch off
  // the note: the FM jack is the preset CV input, FINE is the envelope and
  // VCO drift is gone.
  int32_t pitch = quantizer.Process(
      settings.adc_to_pitch(adc.channel(2)),
      (60 + settings.quantizer_root()) << 7);
  // Check if the pitch has changed to cause an auto-retrigger
  int32_t pitch_delta = pitch - previous_pitch;
  if (settings.data().auto_trig &&
      (pitch_delta >= 0x40 || -pitch_delta >= 0x40)) {
    trigger_detected_flag = true;
  }
  previous_pitch = pitch;
  // The note as played (with the OCTV setting), for the display.
  int32_t played_pitch = pitch + settings.pitch_transposition();
  
  // AD->FM is a deliberate pitch envelope (off by default); it returns to
  // the exact note when the envelope has finished.
  pitch += ad_value * preset_morph.value(MORPH_FM_DEPTH) >> 15;
  
  if (pitch > 16383) {
    pitch = 16383;
  } else if (pitch < 0) {
    pitch = 0;
  }
  
  if (settings.vco_flatten()) {
    pitch = Interpolate88(lut_vco_detune, pitch << 2);
  }
  pitch += settings.pitch_transposition();
  osc.set_pitch(pitch);
  int32_t timbre_knob = settings.adc_to_parameter(0, adc.channel(0));
  int32_t cutoff = filter_type == FILTER_OFF ? 0 : FilterCutoff(
      timbre_knob, filter_env, pitch, true);
  UpdateInfoDisplay(fine, timbre_knob, played_pitch, filter_type);

  if (trigger_flag) {
    osc.Strike();
    if (env_type == ENV_MORPH) {
      envelope.Trigger();
    } else {
      // The full JITR depth: the shapes have no states to weigh it by.
      env_shapes.Trigger(env_type, preset_morph.value(MORPH_JITTER) * 4369 >> 8);
    }
    asym_shaper.Trigger();
    ui.StepMarquee();
    trigger_flag = false;
  }
  
  uint8_t* sync_buffer = sync_samples[render_block];
  int16_t* render_buffer = audio_samples[render_block];
  
  if (settings.GetValue(SETTING_AD_VCA) != 0
    || settings.GetValue(SETTING_AD_TIMBRE) != 0
    || settings.GetValue(SETTING_AD_COLOR) != 0
    || settings.GetValue(SETTING_AD_FM) != 0) {
    memset(sync_buffer, 0, kBlockSize);
  }
  
  osc.Render(sync_buffer, render_buffer, kBlockSize);
  
  // Sample rate and bit reduction, then the filter (which also smooths
  // the reduction's steps), then the VCA and the signature waveshaper.
  int16_t held_sample = 0;
  size_t decimation_factor = decimation_factors[settings.data().sample_rate];
  uint16_t bit_mask = bit_reduction_masks[settings.data().resolution];
  if (decimation_factor != 1 || bit_mask != 0xffff) {
    for (size_t i = 0; i < kBlockSize; ++i) {
      if ((i % decimation_factor) == 0) {
        held_sample = render_buffer[i] & bit_mask;
      }
      render_buffer[i] = held_sample;
    }
  }
  int32_t drive_amount = preset_morph.value(MORPH_DRIVE);
  if (drive_amount) {
    int32_t i = drive_amount >> 8;
    int32_t drive = kDriveGain[i];
    if (i < 15) {
      drive += (kDriveGain[i + 1] - drive) * (drive_amount & 255) >> 8;
    }
    for (size_t i = 0; i < kBlockSize; ++i) {
      render_buffer[i] = SoftClip(render_buffer[i] * drive >> 12);
    }
  }
  filter.Process(
      filter_type,
      cutoff,
      preset_morph.value(MORPH_RESONANCE),
      render_buffer,
      kBlockSize);
  // SUB: a sine one octave down, after the filter (so the low end is there
  // whatever the filter and the model do), before the VCA. Level 1..15 up
  // to 3/4 of full scale, the sum through the soft clipper.
  int32_t sub_amount = preset_morph.value(MORPH_SUB);
  if (sub_amount) {
    static const uint8_t kNoSync[kBlockSize] = { 0 };
    int16_t sub_buffer[kBlockSize];
    int32_t sub_pitch = pitch - (12 << 7);
    sub_osc.set_pitch(sub_pitch < 0 ? 0 : sub_pitch);
    sub_osc.Render(kNoSync, sub_buffer, NULL, kBlockSize);
    int32_t level = sub_amount * 1638 >> 8;  // Q15, 15 -> 0.75
    for (size_t i = 0; i < kBlockSize; ++i) {
      render_buffer[i] = SoftClip(
          render_buffer[i] + (sub_buffer[i] * level >> 15));
    }
  }
  int32_t gain = VcaGain(vca_env);
  uint16_t signature = settings.signature() * settings.signature() * 4095;
  if (signature) {
    for (size_t i = 0; i < kBlockSize; ++i) {
      int16_t sample = render_buffer[i] * gain_lp >> 16;
      gain_lp += (gain - gain_lp) >> 4;
      int16_t warped = ws.Transform(sample);
      render_buffer[i] = Mix(sample, warped, signature);
    }
  } else {
    for (size_t i = 0; i < kBlockSize; ++i) {
      render_buffer[i] = render_buffer[i] * gain_lp >> 16;
      gain_lp += (gain - gain_lp) >> 4;
    }
  }
  render_block = (render_block + 1) % kNumBlocks;
#ifdef PROFILE_LOAD
  // Average over kProfileBlocks, highest average held per shape: restarts
  // whenever another shape is selected.
  uint32_t elapsed = PROFILE_DWT_CYCCNT - profile_start;
  MacroOscillatorShape shape = osc.shape();
  if (shape != profile_shape) {
    profile_shape = shape;
    profile_peak = 0;
    profile_sum = 0;
    profile_count = 0;
    profile_dropouts_seen = profile_dropouts;
  }
  profile_sum += elapsed;
  if (++profile_count == kProfileBlocks) {
    uint32_t load = profile_sum / (kProfileBlocks * kBlockBudget / 100);
    if (load > profile_peak) {
      profile_peak = load;
    }
    ui.set_load(profile_peak > 199 ? 199 : profile_peak,
                profile_dropouts != profile_dropouts_seen);
    profile_sum = 0;
    profile_count = 0;
  }
#endif  // PROFILE_LOAD
#ifdef PROFILE_RENDER
  debug_pin.Low();
#endif
}

int main(void) {
  Init();
  while (1) {
    if (current_scale != settings.GetValue(SETTING_QUANTIZER_SCALE)) {
      current_scale = settings.GetValue(SETTING_QUANTIZER_SCALE);
      // Scale 0 ("OFF") still snaps to semitones: pitch is always in tune.
      quantizer.Configure(scales[current_scale == 0 ? 1 : current_scale]);
    }
    while (render_block != playback_block) {
      RenderBlock();
    }
    ui.DoEvents();
  }
}
