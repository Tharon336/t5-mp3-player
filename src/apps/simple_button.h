// Tiny debounced button for the test apps (the player gets the full buttons module).
#pragma once
#include <Arduino.h>

class SimpleButton {
 public:
  enum Event : uint8_t { NONE, SHORT, LONG };

  explicit SimpleButton(uint8_t pin, bool activeLow = true, uint16_t longMs = 800)
      : _pin(pin), _activeLow(activeLow), _longMs(longMs) {}

  void begin(bool pullup = false) { pinMode(_pin, pullup ? INPUT_PULLUP : INPUT); }

  bool isDown() const { return (digitalRead(_pin) == LOW) == _activeLow; }

  Event poll() {
    bool down = isDown();
    uint32_t now = millis();
    if (down != _lastRaw) {
      _lastRaw = down;
      _changedAt = now;
    }
    if (now - _changedAt < 25) return NONE;  // debounce
    if (down && !_pressed) {
      _pressed = true;
      _pressedAt = now;
      _longSent = false;
    } else if (down && _pressed && !_longSent && now - _pressedAt >= _longMs) {
      _longSent = true;
      return LONG;
    } else if (!down && _pressed) {
      _pressed = false;
      if (!_longSent) return SHORT;
    }
    return NONE;
  }

 private:
  uint8_t _pin;
  bool _activeLow;
  uint16_t _longMs;
  bool _lastRaw = false, _pressed = false, _longSent = false;
  uint32_t _changedAt = 0, _pressedAt = 0;
};
