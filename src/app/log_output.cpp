#include "log_output.h"

#include <Arduino.h>
#include <esp_log.h>
#include <stdio.h>

namespace {

// Longer lines are cut. 256 bytes on the stack of the task that logs.
constexpr size_t LOG_LINE_MAX = 256;

int serialVprintf(const char* fmt, va_list args) {
  char line[LOG_LINE_MAX];
  const int len = vsnprintf(line, sizeof(line), fmt, args);
  if (len <= 0) return len;
  const size_t n = static_cast<size_t>(len) < sizeof(line) ? static_cast<size_t>(len) : sizeof(line) - 1;
  Serial.write(reinterpret_cast<const uint8_t*>(line), n);
  return len;
}

}  // namespace

void logOutputToSerial() {
  esp_log_set_vprintf(serialVprintf);
}
