#pragma once
#include "esphome/core/component.h"
#include "esphome/components/speaker/speaker.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/smart_display/plugin_sound.h"
#include "esphome/components/pomodoro/pomodoro.h"

namespace esphome::pomodoro_chime {

// The part "Chime": hands the timer a way to ring, and plays the chime through the core's sound player, which never
// waits (its loop() hands the speaker what it takes now). The chime follows the screen's volume.
class PomodoroChime : public Component {
 public:
  void setup() override {
    if (!pomodoro_) return;
    pomodoro_->set_chime([this]() {
      if (!chime_on_ || chime_on_->state) sounds_.play(chime_);
    });
    pomodoro_->set_chime_on(chime_on_);
  }
  void loop() override { sounds_.loop(); }
  float get_setup_priority() const override { return setup_priority::LATE; }

  void set_pomodoro(pomodoro::Pomodoro *p) { pomodoro_ = p; }
  void set_speaker(speaker::Speaker *s) { sounds_.set_speaker(s); }
  void set_chime_on(switch_::Switch *s) { chime_on_ = s; }
  void set_chime(tessera::Sound s) { chime_ = s; }

 protected:
  pomodoro::Pomodoro *pomodoro_{};
  switch_::Switch *chime_on_{};
  tessera::Sound chime_;
  tessera::SoundPlayer sounds_;
};

}  // namespace esphome::pomodoro_chime
