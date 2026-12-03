#include "buttons.h"

#if FEATURE_BUTTONS
#include <esp_sleep.h>

namespace buttons {
namespace {

constexpr uint16_t DEBOUNCE_MS = 25;
constexpr uint16_t LONG_MS = 700;
constexpr uint16_t REPEAT_MS = 180;

struct Button {
  uint8_t pin;
  bool repeats;      // held = Repeat events instead of one Long
  bool hasPullup;    // GPIO39 relies on the board pull-up
  bool raw = false, down = false, longSent = false;
  uint32_t changedAt = 0, downAt = 0, lastRepeat = 0;
  Button(uint8_t p, bool rep, bool pullup) : pin(p), repeats(rep), hasPullup(pullup) {}
};

Button btns[] = {
    {PIN_BTN_PLAY, false, false},   {PIN_BTN_NEXT, true, true},    {PIN_BTN_PREV, true, true},
    {PIN_BTN_VOLUP, true, true},    {PIN_BTN_VOLDOWN, true, true}, {PIN_BTN_MENU, false, true},
};
constexpr size_t COUNT = sizeof(btns) / sizeof(btns[0]);

}  // namespace

void begin() {
  for (auto& b : btns) pinMode(b.pin, b.hasPullup ? INPUT_PULLUP : INPUT);
}

bool poll(Event& out) {
  uint32_t now = millis();
  for (size_t i = 0; i < COUNT; i++) {
    Button& b = btns[i];
    bool raw = digitalRead(b.pin) == LOW;
    if (raw != b.raw) {
      b.raw = raw;
      b.changedAt = now;
    }
    if (now - b.changedAt < DEBOUNCE_MS) continue;
    Id id = Id(i);
    if (raw && !b.down) {
      b.down = true;
      b.downAt = now;
      b.longSent = false;
    } else if (raw && b.down && now - b.downAt >= LONG_MS) {
      if (!b.longSent) {
        b.longSent = true;
        b.lastRepeat = now;
        out = {id, b.repeats ? Kind::Repeat : Kind::Long};
        return true;
      }
      if (b.repeats && now - b.lastRepeat >= REPEAT_MS) {
        b.lastRepeat = now;
        out = {id, Kind::Repeat};
        return true;
      }
    } else if (!raw && b.down) {
      b.down = false;
      if (!b.longSent) {
        out = {id, Kind::Short};
        return true;
      }
    }
  }
  return false;
}

bool anyDown() {
  for (auto& b : btns)
    if (digitalRead(b.pin) == LOW) return true;
  return false;
}

void enableWakeup() { esp_sleep_enable_ext0_wakeup(gpio_num_t(PIN_BTN_PLAY), 0); }

const char* name(Id id) {
  static const char* names[] = {"play", "next", "prev", "vol+", "vol-", "menu"};
  return uint8_t(id) < 6 ? names[uint8_t(id)] : "?";
}

}  // namespace buttons
#endif
