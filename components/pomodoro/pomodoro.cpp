#include "pomodoro.h"
#include "esphome/core/hal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace esphome::pomodoro {

using tessera::CardColor;
using tessera::Font;
using tessera::Tone;
namespace ui = tessera::ui;

// Icons of Tessera's set (tile_icon_names.h): timer-outline, play, pause, skip-next, restart.
static const char *const ICON_TIMER = "\U000F051B";
static const char *const ICON_PLAY = "\U000F040A";
static const char *const ICON_PAUSE = "\U000F03E4";
static const char *const ICON_SKIP = "\U000F04AD";
static const char *const ICON_RESET = "\U000F0709";

// Focus in Home Assistant's red, a break in its green: the colour of the bar, the dots and the popup's disc.
static Tone tone_of(Phase phase) { return phase == Phase::FOCUS ? Tone::ALERT : Tone::GOOD; }

static const char *phase_key(Phase phase) {
  return phase == Phase::FOCUS ? "focus" : phase == Phase::SHORT_BREAK ? "short_break" : "long_break";
}

// "24:59": minutes and seconds, the minutes up to 90.
static std::string clock_of(uint32_t seconds) {
  char text[12];
  snprintf(text, sizeof(text), "%u:%02u", static_cast<unsigned>(seconds / 60), static_cast<unsigned>(seconds % 60));
  return text;
}

// A block's fill, set only when it differs: a tile paints every second, and a dot that keeps its colour is not drawn
// again. `kept` holds the colour last set; on_theme forgets it so the new look's colour is set.
static void fill(lv_obj_t *block, lv_color_t colour, lv_color_t &kept, bool &known) {
  if (known && lv_color_eq(colour, kept)) return;
  lv_obj_set_style_bg_color(block, colour, 0);
  kept = colour;
  known = true;
}

// ---- The face: what the tile and the card both draw ----
// The phase at the top left and the rounds as dots at the top right, the time left large under them, a bar of how far
// the phase is, and at the bottom a line of what happens (Paused, Tap to start) with, where there is room, three keys:
// start or pause, skip, start over.
class Face {
 public:
  static constexpr int DOTS = 8, KEYS = 3;
  enum Key { NONE = -1, TOGGLE = 0, SKIP = 1, RESET = 2 };

  // `key` is the size of a key, 0 for a face without keys.
  // `colours`: the face is a tile's, and colours its card while the time runs (a card of the plugin has none).
  void make(lv_obj_t *parent, int width, int height, int key, bool colours = false) {
    colours_ = colours;
    width_ = width;
    height_ = height;
    const bool large = ui::large();
    gap_ = ui::px(large ? 8 : 5);
    const int title = ui::line_height(Font::TITLE), body = ui::line_height(Font::BODY);
    dot_ = ui::px(large ? 9 : 6);
    dot_gap_ = ui::px(large ? 5 : 3);

    phase_ = ui::label(parent, Font::TITLE, theme::INK);
    lv_obj_set_pos(phase_, 0, 0);
    title_ = title;
    for (int i = 0; i < DOTS; ++i) {
      dots_[i] = ui::block(parent, theme::TRACK);
      lv_obj_set_size(dots_[i], dot_, dot_);
      lv_obj_set_style_radius(dots_[i], LV_RADIUS_CIRCLE, 0);
      lv_obj_add_flag(dots_[i], LV_OBJ_FLAG_HIDDEN);
    }

    // The bottom row: the keys on the right, the line of what happens on the left.
    key_ = key;
    const int row = key ? key : body;
    int bottom = height_ - row;
    const int bar = ui::px(large ? 6 : 4);
    bar_h_ = bar;
    int bar_y = bottom - gap_ - bar;
    int room = bar_y - gap_ - (title + gap_ / 2);
    // A small tile gives up the line before the time: the time is what it is for.
    show_status_ = true;
    if (!key && room < ui::line_height(Font::TITLE) + body / 2) {
      show_status_ = false;
      bottom = height_;
      bar_y = height_ - bar;
      room = bar_y - gap_ - (title + gap_ / 2);
    }
    for (int i = 0; i < KEYS; ++i) {
      keys_[i] = nullptr;
      if (!key) continue;
      keys_[i] = ui::block(parent, i == TOGGLE ? theme::ACCENT : theme::TRACK);
      lv_obj_set_size(keys_[i], key, key);
      lv_obj_set_style_radius(keys_[i], LV_RADIUS_CIRCLE, 0);
      key_x_[i] = width_ - (KEYS - i) * key - (KEYS - 1 - i) * gap_;
      lv_obj_set_pos(keys_[i], key_x_[i], bottom);
      icons_[i] = ui::label(keys_[i], Font::ICON_SMALL, i == TOGGLE ? theme::ON_ACCENT : theme::INK);
      lv_obj_set_width(icons_[i], key);
      lv_obj_set_style_text_align(icons_[i], LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_pos(icons_[i], 0, (key - ui::line_height(Font::ICON_SMALL)) / 2);
      ui::set_text(icons_[i], i == TOGGLE ? ICON_PLAY : i == SKIP ? ICON_SKIP : ICON_RESET);
    }
    key_y_ = bottom;

    status_ = ui::label(parent, Font::BODY, theme::MUTED);
    const int keys_w = key ? KEYS * key + KEYS * gap_ : 0;
    lv_obj_set_size(status_, std::max(1, width_ - keys_w), body);
    lv_obj_set_pos(status_, 0, bottom + (row - body) / 2);
    if (!show_status_) lv_obj_add_flag(status_, LV_OBJ_FLAG_HIDDEN);

    track_ = ui::block(parent, theme::TRACK);
    lv_obj_set_size(track_, width_, bar);
    lv_obj_set_pos(track_, 0, bar_y);
    lv_obj_set_style_radius(track_, LV_RADIUS_CIRCLE, 0);
    bar_ = ui::block(parent, theme::ACCENT);
    lv_obj_set_size(bar_, 1, bar);
    lv_obj_set_pos(bar_, 0, bar_y);
    lv_obj_set_style_radius(bar_, LV_RADIUS_CIRCLE, 0);
    lv_obj_add_flag(bar_, LV_OBJ_FLAG_HIDDEN);

    // The time, as large as the room between the title and the bar takes it. First the clocks' own digits (the
    // bedside clock's and the flip clock's, plugin API 0.29), "24:59" in one label. Those are made for a whole page,
    // so on most tiles the climate card's digits come next: they have no colon, so the minutes and the seconds are two
    // labels with two dots between them. Then the card's big number, and smaller faces for the smallest tiles.
    time_top_ = title + gap_ / 2;
    split_ = false;
    Font face = Font::TITLE;
    for (Font f : {Font::DIGITS_PAGE, Font::DIGITS_LARGE, Font::DIGITS, Font::VALUE, Font::HEADLINE, Font::TITLE}) {
      if (ui::line_height(f) > room) continue;
      if (f == Font::DIGITS) {
        if (!ui::covers("0123456789", f)) continue;
        const int lh = ui::line_height(f), dot = std::max(2, lh / 11);
        if (2 * ui::text_width("00", f) + 3 * dot > width_) continue;
        split_ = true;
        dot_size_ = dot;
      } else if (!ui::covers("00:00", f) || ui::text_width("00:00", f) > width_) {
        continue;
      }
      face = f;
      break;
    }
    time_font_ = face;
    const int h = ui::line_height(face);
    time_y_ = time_top_ + std::max(0, (room - h) / 2);
    time_h_ = h;
    time_ = ui::label(parent, face, theme::INK);
    lv_obj_set_size(time_, split_ ? ui::text_width("00", face) + 2 : width_, h);
    lv_obj_set_pos(time_, 0, time_y_);
    if (split_) {
      seconds_ = ui::label(parent, face, theme::INK);
      lv_obj_set_size(seconds_, ui::text_width("00", face) + 2, h);
      for (auto *&d : colon_) {
        d = ui::block(parent, theme::INK);
        lv_obj_set_size(d, dot_size_, dot_size_);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
      }
    }
  }

  void paint(const Pomodoro &p) {
    const Phase phase = p.phase();
    // While the time runs, a tile's card is red for focus and green for a break, the colours a person can give any
    // tile; paused or waiting, it is the card the person chose. On a coloured card the bar, the dots and the second
    // line are drawn from its ink, as Tessera's own tiles do.
    bool tinted = false;
    if (colours_) {
      const CardColor colour = !p.running() ? CardColor::NONE : phase == Phase::FOCUS ? CardColor::RED : CardColor::GREEN;
      ui::set_card_color(colour);
      tinted = colour != CardColor::NONE;
    }
    const lv_color_t soft = lv_color_mix(ui::color(theme::INK), ui::card_color(), 48);
    fill(track_, tinted ? soft : ui::color(theme::TRACK), track_colour_, track_known_);
    ui::set_color(status_, tinted ? theme::SLATE : theme::MUTED);
    ui::set_text(phase_, p.text(phase_key(phase)));
    paint_time(p.left_seconds());

    // What happens: the round while it focuses, what comes next in a break, Paused, or what a tap does.
    std::string line;
    if (p.running() && phase == Phase::FOCUS)
      line = tessera::fill(tessera::fill(p.text("round"), "n", std::to_string(p.done() + 1)).c_str(), "total",
                           std::to_string(p.rounds()));
    else if (p.running())
      line = p.text("focus_next");
    else if (!p.waiting())
      line = p.text("paused");
    else
      line = p.text(key_ ? "ready" : "tap_start");
    if (show_status_) ui::set_text(status_, line);

    // The dots: one per focus of the set, coloured once it is done. They stand on the title's line, on the right.
    const int count = std::min(p.rounds(), static_cast<int>(DOTS));
    const int dots_w = count * dot_ + (count - 1) * dot_gap_;
    const bool dots = dots_w <= width_ / 2;
    if (count != shown_dots_ || dots != dots_on_) {
      shown_dots_ = count;
      dots_on_ = dots;
      for (int i = 0; i < DOTS; ++i) {
        if (!dots || i >= count) {
          lv_obj_add_flag(dots_[i], LV_OBJ_FLAG_HIDDEN);
          continue;
        }
        lv_obj_remove_flag(dots_[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(dots_[i], width_ - dots_w + i * (dot_ + dot_gap_), (title_ - dot_) / 2);
      }
      lv_obj_set_width(phase_, std::max(1, width_ - (dots ? dots_w + gap_ : 0)));
    }
    const lv_color_t done = tinted ? ui::color(theme::INK) : ui::tone_color(Tone::ALERT, theme::ACCENT);
    const lv_color_t open = tinted ? soft : ui::color(theme::TRACK);
    for (int i = 0; i < count; ++i) fill(dots_[i], i < p.done() ? done : open, dot_colour_[i], dot_known_[i]);

    // The bar: how far the phase is, in its colour while it runs and grey while it is paused.
    const uint32_t total = std::max<uint32_t>(1, p.total_seconds());
    const uint32_t gone = total - std::min(total, p.left_seconds());
    const int w = p.waiting() ? 0 : static_cast<int>(static_cast<uint64_t>(width_) * gone / total);
    if (w != bar_w_) {
      bar_w_ = w;
      if (w <= 0) {
        lv_obj_add_flag(bar_, LV_OBJ_FLAG_HIDDEN);
      } else {
        lv_obj_remove_flag(bar_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_width(bar_, std::max(w, bar_h_));
      }
    }
    const lv_color_t bar = tinted        ? ui::color(theme::INK)
                           : p.running() ? ui::tone_color(tone_of(phase), theme::ACCENT)
                                         : ui::color(theme::MUTED);
    fill(bar_, bar, bar_colour_, bar_known_);

    if (keys_[TOGGLE]) ui::set_text(icons_[TOGGLE], p.running() ? ICON_PAUSE : ICON_PLAY);
  }

  void restyle(const Pomodoro &p) {
    ui::set_color(phase_, theme::INK);
    ui::set_color(time_, theme::INK);
    if (seconds_) ui::set_color(seconds_, theme::INK);
    for (auto *d : colon_)
      if (d) lv_obj_set_style_bg_color(d, ui::color(theme::INK), 0);
    ui::set_color(status_, theme::MUTED);
    lv_obj_set_style_bg_color(track_, ui::color(theme::TRACK), 0);
    for (int i = 0; i < KEYS; ++i) {
      if (!keys_[i]) continue;
      lv_obj_set_style_bg_color(keys_[i], ui::color(i == TOGGLE ? theme::ACCENT : theme::TRACK), 0);
      ui::set_color(icons_[i], i == TOGGLE ? theme::ON_ACCENT : theme::INK);
    }
    for (bool &k : dot_known_) k = false;
    bar_known_ = track_known_ = false;
    paint(p);
  }

  // The key under the finger, with half a gap around each so a finger beside it still finds it.
  Key key_at(tessera::Point at) const {
    if (!key_ || at.x < 0 || at.y < key_y_ - gap_ / 2) return NONE;
    for (int i = 0; i < KEYS; ++i)
      if (at.x >= key_x_[i] - gap_ / 2 && at.x < key_x_[i] + key_ + gap_ / 2) return static_cast<Key>(i);
    return NONE;
  }
  bool has_keys() const { return key_ > 0; }
  // A tap on the top row: the phase's name and the dots (and the card's padding above them).
  bool on_head(tessera::Point at) const {
    if (at.x < 0 && at.y < 0) return false;  // the screen could not say where
    return at.y < title_ + gap_ / 2;
  }

 private:
  // "24:59": in one label, or in the split look the minutes, the two dots and the seconds, placed from the width of
  // the minutes (one digit for a break of 5 minutes, two for a focus) only when that changes.
  void paint_time(uint32_t left) {
    if (!split_) {
      ui::set_text(time_, clock_of(left));
      return;
    }
    char minutes[6], seconds[4];
    snprintf(minutes, sizeof(minutes), "%u", static_cast<unsigned>(left / 60));
    snprintf(seconds, sizeof(seconds), "%02u", static_cast<unsigned>(left % 60));
    ui::set_text(time_, minutes);
    ui::set_text(seconds_, seconds);
    const int w = ui::text_width(minutes, time_font_);
    if (w == minutes_w_) return;
    minutes_w_ = w;
    lv_obj_set_width(time_, w + 2);
    // The dots stand where a colon's would: about the middle of the digits, which fill the lower part of the line.
    const int x = w + dot_size_;
    lv_obj_set_pos(colon_[0], x, time_y_ + time_h_ * 40 / 100 - dot_size_ / 2);
    lv_obj_set_pos(colon_[1], x, time_y_ + time_h_ * 70 / 100 - dot_size_ / 2);
    lv_obj_set_pos(seconds_, x + 2 * dot_size_, time_y_);
  }

  int width_ = 0, height_ = 0, gap_ = 0, title_ = 0, time_top_ = 0, key_ = 0, key_y_ = 0;
  int time_y_ = 0, time_h_ = 0, dot_size_ = 0, minutes_w_ = -1;
  bool split_ = false;
  Font time_font_ = Font::TITLE;
  lv_obj_t *seconds_{}, *colon_[2] = {};
  int dot_ = 0, dot_gap_ = 0, bar_h_ = 0, shown_dots_ = -1, bar_w_ = -1;
  int key_x_[KEYS] = {};
  bool show_status_ = true, dots_on_ = false, bar_known_ = false, track_known_ = false, colours_ = false;
  bool dot_known_[DOTS] = {};
  lv_color_t dot_colour_[DOTS] = {}, bar_colour_ = {}, track_colour_ = {};
  lv_obj_t *phase_{}, *time_{}, *status_{}, *track_{}, *bar_{};
  lv_obj_t *dots_[DOTS] = {}, *keys_[KEYS] = {}, *icons_[KEYS] = {};
};

static void press(Pomodoro *p, Face::Key key) {
  if (key == Face::TOGGLE) p->toggle();
  else if (key == Face::SKIP) p->skip();
  else if (key == Face::RESET) p->reset();
}

// ---- The tile ----
class TimerTile : public tessera::Tile {
 public:
  explicit TimerTile(Pomodoro *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    // Keys only where they fit: two columns or more, and each at least 7 mm, as anything a finger touches.
    int key = 0;
    if (c.columns >= 2) {
      const int want = std::min(ui::mm(9), c.height / 3);
      if (want >= ui::mm(7) && 3 * want + 3 * ui::px(8) <= c.width * 3 / 5) key = want;
    }
    tile_ = c.tile;
    face_.make(c.parent, c.width, c.height, key, true);
  }
  void on_tick(uint32_t) override { face_.paint(*plugin_); }
  void on_theme() override { face_.restyle(*plugin_); }

  // One tap, one thing: the top row (the phase and the dots) opens the card, with Start, Skip and Reset, as a hold
  // opens the card of Tessera's own tiles; a key does what it shows; a tap anywhere else starts or pauses.
  void on_tap() override {
    const tessera::Point at = tessera::tap_point();
    if (face_.on_head(at)) {
      tessera::open_card(plugin_->plugin_id(), "timer", "", tile_);
      return;
    }
    const Face::Key key = face_.key_at(at);
    press(plugin_, key == Face::NONE ? Face::TOGGLE : key);
    face_.paint(*plugin_);
  }

 private:
  Pomodoro *plugin_;
  Face face_;
  int tile_ = -1;
};

// ---- The card: the timer large, with its keys ----
class TimerCard : public tessera::Card {
 public:
  explicit TimerCard(Pomodoro *plugin) : plugin_(plugin) {}

  void open(const tessera::CardContext &c) override {
    const int key = std::max(ui::mm(7), std::min(ui::mm(12), c.height / 4));
    face_.make(c.parent, c.width, c.height, key);
    face_.paint(*plugin_);
  }
  void on_tick(uint32_t) override { face_.paint(*plugin_); }
  void on_theme() override { face_.restyle(*plugin_); }
  // Only the keys take a tap here: the card is where a person goes to skip or start over, on purpose.
  void on_tap() override {
    const Face::Key key = face_.key_at(tessera::tap_point());
    if (key == Face::NONE) return;
    press(plugin_, key);
    face_.paint(*plugin_);
  }

 private:
  Pomodoro *plugin_;
  Face face_;
};

// ---- The popup: time is up ----
// A disc in the colour of what comes next, what ended, what comes now, and a key to start it (or, with Auto start,
// the words that it has started). A ring ripples from the disc for half a minute;
// it closes by itself after five minutes.
class TimeUp : public tessera::Popup {
 public:
  TimeUp(Pomodoro *plugin, Phase ended, Phase next, bool started)
      : plugin_(plugin), ended_(ended), next_(next), started_(started) {}

  void open(const tessera::PopupContext &c) override {
    const int gap = ui::px(ui::large() ? 12 : 8);
    // A ring that ripples out of the disc while the popup is new: the eye finds it on a screen without a speaker.
    ring_ = ui::block(c.parent, theme::ACCENT);
    lv_obj_set_size(ring_, c.key, c.key);
    lv_obj_set_style_radius(ring_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_pos(ring_, 0, 0);
    lv_obj_set_style_bg_color(ring_, ui::tone_color(tone_of(next_), theme::ACCENT), 0);
    ui::animate(ring_, tessera::Motion::RIPPLE, 1400);
    disc_ = ui::block(c.parent, theme::ACCENT);
    lv_obj_set_size(disc_, c.key, c.key);
    lv_obj_set_style_radius(disc_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_pos(disc_, 0, 0);
    lv_obj_set_style_bg_color(disc_, ui::tone_color(tone_of(next_), theme::ACCENT), 0);
    icon_ = ui::label(disc_, Font::ICON_SMALL, theme::ON_ACCENT);
    lv_obj_set_width(icon_, c.key);
    lv_obj_set_style_text_align(icon_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(icon_, 0, (c.key - ui::line_height(Font::ICON_SMALL)) / 2);
    ui::set_text(icon_, ICON_TIMER);

    title_ = ui::label(c.parent, Font::TITLE, theme::INK);
    const int x = c.key + gap;
    lv_obj_set_width(title_, std::max(1, c.width - x - c.corner));
    lv_obj_set_pos(title_, x, (c.key - ui::line_height(Font::TITLE)) / 2);
    ui::set_text(title_, plugin_->text(ended_ == Phase::FOCUS ? "focus_done" : "break_done"));

    int y = c.key + gap;
    words_ = ui::text(c.parent, Font::BODY_LARGE, theme::MUTED);
    lv_obj_set_width(words_, c.width);
    lv_obj_set_height(words_, 2 * ui::line_height(Font::BODY_LARGE));
    lv_obj_set_pos(words_, 0, y);
    ui::set_text(words_, words());
    y += 2 * ui::line_height(Font::BODY_LARGE) + gap;

    key_ = ui::block(c.parent, theme::ACCENT);
    key_h_ = std::max(ui::mm(9), ui::line_height(Font::BODY_LARGE) + 2 * ui::px(8));
    lv_obj_set_size(key_, c.width, key_h_);
    lv_obj_set_pos(key_, 0, y);
    key_y_ = y;
    label_ = ui::label(key_, Font::BODY_LARGE, theme::ON_ACCENT);
    lv_obj_set_width(label_, c.width);
    lv_obj_set_style_text_align(label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(label_, 0, (key_h_ - ui::line_height(Font::BODY_LARGE)) / 2);
    ui::set_text(label_, plugin_->text(next_ == Phase::FOCUS ? "start_focus" : "start_break"));
    if (started_) lv_obj_add_flag(key_, LV_OBJ_FLAG_HIDDEN);
  }

  void on_tick(uint32_t) override {
    // The ripple for half a minute, then still; the popup itself stays five minutes unless someone closes it.
    if (++seconds_ == 30) ui::still(ring_);
    if (seconds_ >= 300) tessera::close_popup(plugin_);
  }

  void on_theme() override {
    lv_obj_set_style_bg_color(disc_, ui::tone_color(tone_of(next_), theme::ACCENT), 0);
    lv_obj_set_style_bg_color(ring_, ui::tone_color(tone_of(next_), theme::ACCENT), 0);
    lv_obj_set_style_bg_color(key_, ui::color(theme::ACCENT), 0);
    ui::set_color(icon_, theme::ON_ACCENT);
    ui::set_color(title_, theme::INK);
    ui::set_color(words_, theme::MUTED);
    ui::set_color(label_, theme::ON_ACCENT);
  }

  // The key starts what comes next; a tap anywhere else does nothing (the close key is the core's).
  void on_tap() override {
    if (started_) return;
    const tessera::Point at = tessera::tap_point();
    if (at.y < key_y_ || at.y >= key_y_ + key_h_) return;
    if (!plugin_->running()) plugin_->toggle();
    tessera::close_popup(plugin_);
  }

 private:
  std::string words() const {
    if (next_ == Phase::FOCUS) {
      const std::string round = std::to_string(plugin_->done() + 1);
      return tessera::fill(plugin_->text(started_ ? "focus_started" : "focus_ready"), "n", round);
    }
    const char *form = next_ == Phase::LONG_BREAK ? (started_ ? "long_started" : "long_ready")
                                                  : (started_ ? "short_started" : "short_ready");
    return tessera::format(plugin_->text(form), plugin_->minutes(next_));
  }

  Pomodoro *plugin_;
  Phase ended_, next_;
  bool started_;
  int seconds_ = 0, key_y_ = 0, key_h_ = 0;
  lv_obj_t *ring_{}, *disc_{}, *icon_{}, *title_{}, *words_{}, *key_{}, *label_{};
};

// ---- The timer ----

int Pomodoro::read(number::Number *n, int fallback, int low, int high) {
  if (!n || std::isnan(n->state)) return fallback;
  return std::max(low, std::min(high, static_cast<int>(std::lround(n->state))));
}

int Pomodoro::minutes(Phase phase) const {
  switch (phase) {
    case Phase::FOCUS: return read(focus_, 25, 1, 90);
    case Phase::SHORT_BREAK: return read(short_, 5, 1, 30);
    default: return read(long_, 15, 1, 60);
  }
}

int Pomodoro::rounds() const { return read(rounds_, 4, 2, 8); }

uint32_t Pomodoro::left_seconds() const {
  uint32_t ms = left_ms_;
  if (running_) {
    const int32_t left = static_cast<int32_t>(end_ms_ - millis());
    ms = left > 0 ? static_cast<uint32_t>(left) : 0;
  }
  return (ms + 999) / 1000;
}

void Pomodoro::setup() {
  add_tile("timer", [this]() { return new TimerTile(this); });
  add_card("timer", [this]() { return new TimerCard(this); });
  left_ms_ = total_seconds() * 1000u;
}

void Pomodoro::on_interval(uint32_t now_ms) {
  if (running_) {
    if (static_cast<int32_t>(now_ms - end_ms_) >= 0) advance(true);
  } else if (fresh_) {
    // A phase that has not run yet takes a new length from the settings at once.
    left_ms_ = total_seconds() * 1000u;
  }
}

void Pomodoro::begin(Phase phase, bool run) {
  phase_ = phase;
  fresh_ = true;
  running_ = false;
  left_ms_ = total_seconds() * 1000u;
  if (run) toggle();
}

void Pomodoro::toggle() {
  if (running_) {
    left_ms_ = left_seconds() * 1000u;
    running_ = false;
  } else {
    if (!fresh_ && left_ms_ == 0) left_ms_ = total_seconds() * 1000u;
    end_ms_ = millis() + left_ms_;
    running_ = true;
    fresh_ = false;
  }
  publish();
  tessera::refresh();
}

// On to the next phase: by the clock (`ended`), with the chime, the popup and Auto start, or by Skip, which keeps
// running if it ran. A focus counts as done either way; a long break starts a new set.
void Pomodoro::advance(bool ended) {
  const Phase was = phase_;
  const bool ran = running_;
  Phase next;
  if (was == Phase::FOCUS) {
    done_ = std::min(done_ + 1, rounds());
    next = done_ >= rounds() ? Phase::LONG_BREAK : Phase::SHORT_BREAK;
  } else {
    if (was == Phase::LONG_BREAK) done_ = 0;
    next = Phase::FOCUS;
  }
  const bool run = ended ? (auto_start_ && auto_start_->state) : ran;
  begin(next, run);
  if (ended) {
    if (ring_) ring_();
    if (!popup_ || popup_->state)
      tessera::show_popup(this, [this, was, next, run]() { return new TimeUp(this, was, next, run); });
  }
  publish();
  tessera::refresh();
}

void Pomodoro::skip() { advance(false); }

void Pomodoro::reset() {
  done_ = 0;
  begin(Phase::FOCUS, false);
  publish();
  tessera::refresh();
}

// What Home Assistant sees: the phase (idle while nothing has run in this set) and whether the time counts down.
void Pomodoro::publish() {
  if (phase_sensor_) {
    const char *phase = idle() ? "idle" : phase_key(phase_);
    if (phase_sensor_->state != phase) phase_sensor_->publish_state(phase);
  }
  if (running_sensor_) running_sensor_->publish_state(running_);
}

// The same settings on the screen's own settings page (Settings, Plugins, Pomodoro), and a row that opens the card.
bool Pomodoro::settings(tessera::SettingsPage &page) {
  page.title = text("title");
  page.icon = ICON_TIMER;
  page.card(text("open_card"), ICON_TIMER, "timer");
  auto number_row = [this, &page](const char *label, number::Number *n, int low, int high, int fallback,
                                  const char *unit) {
    page.number(text(label), low, high, 1, unit, [n, fallback, low, high]() { return read(n, fallback, low, high); },
                [n](int value) {
                  if (!n) return;
                  auto call = n->make_call();
                  call.set_value(value);
                  call.perform();
                });
  };
  number_row("set_focus", focus_, 1, 90, 25, text("unit_min"));
  number_row("set_short", short_, 1, 30, 5, text("unit_min"));
  number_row("set_long", long_, 1, 60, 15, text("unit_min"));
  number_row("set_rounds", rounds_, 2, 8, 4, "");
  auto toggle_row = [this, &page](const char *label, switch_::Switch *s, bool fallback) {
    page.toggle(text(label), [s, fallback]() { return s ? s->state : fallback; },
                [s](bool on) { if (s) on ? s->turn_on() : s->turn_off(); });
  };
  toggle_row("set_auto", auto_start_, false);
  toggle_row("set_popup", popup_, true);
  if (chime_on_) toggle_row("set_chime", chime_on_, true);
  return true;
}

}  // namespace esphome::pomodoro
