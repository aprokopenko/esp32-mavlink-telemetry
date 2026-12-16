#pragma once
// BOOT button (GPIO0, active low): short and long presses. Poll it often (each ~20 ms).
// LONG comes when the hold time reaches longMs (the release after it gives nothing).
// SHORT comes at the release, when the hold time was shorter.

#include <stdint.h>

class BootButton {
public:
  enum class Press : uint8_t { NONE, SHORT, LONG };

  BootButton(uint8_t pin, uint32_t debounceMs, uint32_t longMs);
  void begin();
  Press poll(uint32_t now_ms);

private:
  uint8_t _pin;
  uint32_t _debounceMs;
  uint32_t _longMs;

  bool _down = false;      // stable state after the debounce
  bool _longDone = false;  // LONG was given for this press
  uint32_t _changeMs = 0;  // time of the last stable change
};
