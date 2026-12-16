#pragma once
// BOOT button (GPIO0, active low). Poll it often (each ~20 ms).

#include <stdint.h>

class BootButton {
public:
  BootButton(uint8_t pin, uint32_t debounceMs);
  void begin();
  // true once for each press (at the press, after the debounce).
  bool poll(uint32_t now_ms);

private:
  uint8_t _pin;
  uint32_t _debounceMs;

  bool _down = false;      // stable state after the debounce
  uint32_t _changeMs = 0;  // time of the last stable change
};
