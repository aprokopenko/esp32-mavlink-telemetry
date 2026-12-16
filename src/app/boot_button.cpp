#include "boot_button.h"

#include <Arduino.h>

BootButton::BootButton(uint8_t pin, uint32_t debounceMs) : _pin(pin), _debounceMs(debounceMs) {}

void BootButton::begin() { pinMode(_pin, INPUT_PULLUP); }

bool BootButton::poll(uint32_t now_ms) {
  const bool down = digitalRead(_pin) == LOW;
  if (down == _down || now_ms - _changeMs < _debounceMs) return false;
  _down = down;
  _changeMs = now_ms;
  return down;
}
