#include "boot_button.h"

#include <Arduino.h>

BootButton::BootButton(uint8_t pin, uint32_t debounceMs, uint32_t longMs)
  : _pin(pin), _debounceMs(debounceMs), _longMs(longMs) {}

void BootButton::begin() { pinMode(_pin, INPUT_PULLUP); }

BootButton::Press BootButton::poll(uint32_t now_ms) {
  const bool down = digitalRead(_pin) == LOW;
  const uint32_t held = now_ms - _changeMs;

  if (down != _down && held >= _debounceMs) {
    _down = down;
    _changeMs = now_ms;
    if (down) {
      _longDone = false;
      return Press::NONE;
    }
    return _longDone ? Press::NONE : Press::SHORT;
  }
  if (_down && !_longDone && held >= _longMs) {
    _longDone = true;
    return Press::LONG;
  }
  return Press::NONE;
}
