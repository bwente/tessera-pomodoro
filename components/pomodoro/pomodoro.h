#pragma once
#include <functional>
#include "esphome/core/component.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/number/number.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::pomodoro {

// The three phases of a round: focus, then a short break, and a long break after the last focus of a set.
enum class Phase : uint8_t { FOCUS, SHORT_BREAK, LONG_BREAK };

// The plugin and the timer. The timer lives here, not in a tile: a tile object comes and goes with its page (a board
// without PSRAM makes a new one when the page comes back), and the card and the popup show the same timer. It counts
// with millis() in on_interval, so it runs on while the page, the card or the screen's light changes.
class Pomodoro : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_ready() override { publish(); }
  void on_interval(uint32_t now_ms) override;
  bool settings(tessera::SettingsPage &page) override;

  void set_focus(number::Number *n) { focus_ = n; }
  void set_short_break(number::Number *n) { short_ = n; }
  void set_long_break(number::Number *n) { long_ = n; }
  void set_rounds(number::Number *n) { rounds_ = n; }
  void set_auto_start(switch_::Switch *s) { auto_start_ = s; }
  void set_popup(switch_::Switch *s) { popup_ = s; }
  void set_phase_sensor(text_sensor::TextSensor *s) { phase_sensor_ = s; }
  void set_running_sensor(binary_sensor::BinarySensor *s) { running_sensor_ = s; }
  // The part "Chime" (components/pomodoro_chime) hands the timer a way to ring, and its switch for the settings page.
  void set_chime(std::function<void()> ring) { ring_ = std::move(ring); }
  void set_chime_on(switch_::Switch *s) { chime_on_ = s; }

  // What the tile, the card and the popup show.
  Phase phase() const { return phase_; }
  bool running() const { return running_; }
  // Not started yet: the phase waits for a tap with its whole time (Idle when it is the first focus of a set).
  bool waiting() const { return fresh_ && !running_; }
  bool idle() const { return waiting() && phase_ == Phase::FOCUS && done_ == 0; }
  uint32_t left_seconds() const;
  uint32_t total_seconds() const { return minutes(phase_) * 60u; }
  int done() const { return done_; }
  int rounds() const;
  int minutes(Phase phase) const;

  // What a finger does.
  void toggle();  // start or pause
  void skip();    // on to the next phase now
  void reset();   // back to the first focus, no rounds done

 protected:
  void begin(Phase phase, bool run);
  void advance(bool ended);
  void publish();
  static int read(number::Number *n, int fallback, int low, int high);

  number::Number *focus_{}, *short_{}, *long_{}, *rounds_{};
  switch_::Switch *auto_start_{}, *popup_{}, *chime_on_{};
  text_sensor::TextSensor *phase_sensor_{};
  binary_sensor::BinarySensor *running_sensor_{};
  std::function<void()> ring_;

  Phase phase_ = Phase::FOCUS;
  bool running_ = false;
  bool fresh_ = true;      // the phase has not run yet: its time follows the settings
  uint32_t end_ms_ = 0;    // while running: millis() when it is up
  uint32_t left_ms_ = 0;   // while not running: what is left
  int done_ = 0;           // focus rounds done in this set
};

}  // namespace esphome::pomodoro
