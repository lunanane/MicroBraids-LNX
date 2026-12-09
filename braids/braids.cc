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
#include "braids/envelope_morph.h"
#include "braids/filter.h"
#include "braids/macro_oscillator.h"
#include "braids/quantizer.h"
#include "braids/signature_waveshaper.h"
#include "braids/ui.h"

#include "braids/quantizer_scales.h"

// #define PROFILE_RENDER 1

using namespace braids;
using namespace std;
using namespace stmlib;


const size_t kNumBlocks = 4;
const size_t kBlockSize = 24;

MacroOscillator osc;
Envelope envelope;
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

bool trigger_detected_flag;
volatile bool trigger_flag;
uint16_t trigger_delay;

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
const uint32_t kBlockBudget = F_CPU / 96000 * kBlockSize;
uint32_t profile_peak;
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

void Init() {
  sys.Init(F_CPU / 96000 - 1, true);
  settings.Init();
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


// VCA gain from the envelope: depth (0 = VCA off, 15 = fully closed between
// notes) and asymmetry (0..15). Asymmetry lifts the floor a little (at most
// 1/8, so a closed VCA leaks about -18 dB) and bends the envelope with
// y + a * y * (1 - y): steeper at the bottom than at the top, so the sound
// opens early and lingers.
int32_t VcaGain(uint32_t envelope) {
  int32_t depth = settings.GetValue(SETTING_AD_VCA);
  if (depth == 0) {
    return 65535;
  }
  int32_t asym = settings.env_asym();
  int32_t y = envelope;
  y += (((y * (65535 - y)) >> 16) * asym) / 15;
  int32_t floor = asym << 9;  // 15 << 9 = 7680, about 1/8 of full scale
  y = floor + (((y >> 1) * (65535 - floor)) >> 15);  // no int32 overflow
  if (y > 65535) {
    y = 65535;
  }
  // depth 15: gain = y. Lower depths keep part of the sound always open.
  return 65535 - (((65535 - y) * depth) / 15);
}

// With the filter on, the COLOR knob walks one path through the oscillator's
// TIMBRE x COLOR plane (TIMBRE is the filter cutoff now). Timbre leads and
// color follows: the bottom of the knob is the plainest sound (timbre 0,
// color low), first timbre opens while color dips, then color catches up,
// and the top is both at full.
const int16_t kColorPath[5][2] = {
  // timbre, color
  { 0, 8192 },
  { 14000, 6000 },
  { 22000, 16384 },
  { 27000, 28000 },
  { 32767, 32767 },
};

void ColorPath(int32_t position, uint16_t* parameters) {
  CONSTRAIN(position, 0, 32767);
  int32_t segment = position >> 13;  // 0..3
  int32_t frac = position & 8191;
  for (int i = 0; i < 2; ++i) {
    int32_t a = kColorPath[segment][i];
    int32_t b = kColorPath[segment + 1][i];
    parameters[i] = a + ((b - a) * frac >> 13);
  }
}

// Filter cutoff, in 1/128 semitones. The TIMBRE knob (plus its jack through
// the small attenuverter next to it) spans 20 Hz to 13 kHz; the envelope
// adds up to 8 octaves (envelope -> FLT setting) and the cutoff follows the
// played note at half rate around middle C.
int32_t FilterCutoff(int32_t knob, uint32_t envelope, int32_t pitch) {
  static int32_t knob_lp = 0;
  CONSTRAIN(knob, 0, 32767);
  knob_lp += (knob - knob_lp) >> 3;  // trims ADC noise, ~2 ms
  int32_t note = 1984 + (knob_lp * 225 >> 9);  // 15.5 .. 128 semitones
  note += static_cast<int32_t>(envelope) *
      settings.GetValue(SETTING_AD_TIMBRE) * 819 >> 16;
  note += (pitch - (60 << 7)) >> 1;
  return note;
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
  // FINE knob: morphs attack, decay and their curves (envelope_morph.h).
  // It no longer touches the pitch.
  int32_t fine = internal_adc.value() + 32768;
  CONSTRAIN(fine, 0, 65535);
  EnvelopeMorph morph;
  ComputeEnvelopeMorph(fine, &morph);
  envelope.UpdateMorph(
      morph.attack, morph.decay, morph.attack_curve, morph.decay_curve);
  uint32_t ad_value = envelope.Render();
  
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
    position += ad_value * settings.GetValue(SETTING_AD_COLOR) >> 5;
    ColorPath(position, parameters);
  } else {
    for (uint16_t i = 0; i < 2; ++i) {
      int32_t value = settings.adc_to_parameter(i, adc.channel(i));
      Setting ad_mod_setting = i == 0 ? SETTING_AD_TIMBRE : SETTING_AD_COLOR;
      value += ad_value * settings.GetValue(ad_mod_setting) >> 5;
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
  
  // AD->FM is a deliberate pitch envelope (off by default); it returns to
  // the exact note when the envelope has finished.
  pitch += ad_value * settings.GetValue(SETTING_AD_FM) >> 7;
  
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
  int32_t cutoff = filter_type == FILTER_OFF ? 0 : FilterCutoff(
      settings.adc_to_parameter(0, adc.channel(0)), ad_value, pitch);

  if (trigger_flag) {
    osc.Strike();
    envelope.Trigger(ENV_SEGMENT_ATTACK);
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
  filter.Process(
      filter_type,
      cutoff,
      settings.GetValue(SETTING_FILTER_RESONANCE),
      render_buffer,
      kBlockSize);
  int32_t gain = VcaGain(ad_value);
  uint16_t signature = settings.signature() * settings.signature() * 4095;
  for (size_t i = 0; i < kBlockSize; ++i) {
    int16_t sample = render_buffer[i] * gain_lp >> 16;
    gain_lp += (gain - gain_lp) >> 4;
    int16_t warped = ws.Transform(sample);
    render_buffer[i] = Mix(sample, warped, signature);
  }
  render_block = (render_block + 1) % kNumBlocks;
#ifdef PROFILE_LOAD
  // Peak hold per shape: restarts whenever another shape is selected.
  uint32_t elapsed = PROFILE_DWT_CYCCNT - profile_start;
  MacroOscillatorShape shape = osc.shape();
  if (shape != profile_shape) {
    profile_shape = shape;
    profile_peak = 0;
  }
  if (elapsed > profile_peak) {
    profile_peak = elapsed;
    uint32_t load = profile_peak * 100 / kBlockBudget;
    ui.set_load(load > 199 ? 199 : load);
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
