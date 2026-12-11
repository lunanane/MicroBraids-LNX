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
// User interface.

#ifndef BRAIDS_UI_H_
#define BRAIDS_UI_H_

#include "stmlib/stmlib.h"

#include "stmlib/ui/event_queue.h"

#include "braids/drivers/display.h"
#include "braids/drivers/encoder.h"
#include "braids/settings.h"

namespace braids {

enum UiMode {
  MODE_SPLASH,
  MODE_EDIT,
  MODE_MENU,
  MODE_CALIBRATION_STEP_1,
  MODE_CALIBRATION_STEP_2,
  MODE_MARQUEE_EDITOR,
  MODE_PRESET_LOAD,  // turning picks a saved preset, a click loads it
  MODE_PRESET_SAVE  // turning picks the slot
};

class Ui {
 public:
  Ui() { }
  ~Ui() { }
  
  void Init();
  void Poll();
  void DoEvents();
  void FlushEvents();
  void Print(const char* text) {
    display_.Print(text);
  }
  void PrintDebugInteger(uint16_t x) {
    char buffer[5];
    buffer[4] = '\0';
    for (uint16_t i = 0; i < 4; ++i) {
      buffer[3 - i] = '0' + (x % 10);
      x /= 10;
    }
    Print(buffer);
  }
  
  inline void UpdateCv(
      int16_t cv_param,
      int16_t cv_color,
      int16_t cv_pitch,
      int16_t cv_fm) {
    cv_[0] = cv_param;
    cv_[1] = cv_color;
    cv_[2] = cv_pitch;
    cv_[3] = cv_fm;
  }
  
  inline void StepMarquee() {
    marquee_step_++;
    blink_ = true;
  }
  
  inline bool paques() const {
    return mode_ == MODE_MENU && \
        setting_ == SETTING_MARQUEE && \
        settings.paques();
  }
  
  // A short readout on the main screen (envelope shape, filter cutoff,
  // note), shown for a moment after the control behind it moves. Any
  // encoder action brings the shape name back at once.
  void ShowInfo(const char* text);

#ifdef PROFILE_LOAD
  // Render load of the current shape, in percent of the block budget
  // (average over 1/4 s, the highest since the shape was selected), and
  // whether the audio ran dry (a dropout) since then.
  inline void set_load(uint8_t load, bool dropout) {
    load_ = load;
    dropout_ = dropout;
  }
#endif  // PROFILE_LOAD

  // CV recall of presets waits while LOAD or SAVE is open: a CV set up for
  // saving must not first load the preset already tied to it.
  inline bool preset_mode() const {
    return mode_ == MODE_PRESET_LOAD || mode_ == MODE_PRESET_SAVE;
  }

  // Overrides oscillator shape display when in meta mode.
  inline void set_meta_shape(MacroOscillatorShape shape) {
    meta_shape_ = shape;
  }
  
 private:
  void OnIncrement(const stmlib::Event& event);
  void OnClick();
  void OnLongClick();
  void RefreshDisplay();
  void ShowMessage(const char* text);

  stmlib::EventQueue<16> queue_;
  
  uint32_t encoder_press_time_;
  bool inhibit_further_switch_events_;
  
  int16_t value_;
  uint8_t sub_clock_;
  
  UiMode mode_;
  int16_t setting_index_;
  Setting setting_;
  
  Display display_;
  Encoder encoder_;
  
  int16_t adc_code_c2_;
  int16_t adc_code_min_[2];
  int16_t cv_[4];
  
  uint8_t splash_frame_;
  uint8_t marquee_step_;
  uint8_t marquee_character_;
  bool marquee_dirty_character_;
  bool blink_;
  
  MacroOscillatorShape meta_shape_;
  // A word shown in the menu for a second ("C OK", "S CV").
  const char* message_;
  uint32_t message_time_;
  int16_t preset_slot_;
  char info_text_[kDisplayWidth + 1];
  uint32_t info_time_;
  bool info_active_;

#ifdef PROFILE_LOAD
  uint8_t load_;
  bool dropout_;
  // Time of the last encoder event. The event queue's own idle time cannot
  // be used: every display refresh touches it.
  uint32_t last_input_time_;
#endif  // PROFILE_LOAD

  DISALLOW_COPY_AND_ASSIGN(Ui);
};

}  // namespace braids

#endif // BRAIDS_UI_H_
