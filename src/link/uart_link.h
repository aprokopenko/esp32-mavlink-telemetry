#pragma once
#include <stddef.h>
#include <stdint.h>
#include <Arduino.h>
#include "byte_link.h"

class UartLink : public ByteLink {
public:
  UartLink(uint8_t uartNum, uint8_t txPin, uint8_t rxPin, uint32_t baud, size_t rxBufferSize, size_t txBufferSize);
  bool begin() override;
  // Non-blocking. Returns the number of bytes read (0 when no data).
  size_t read(uint8_t *buf, size_t len) override;
  // Returns the number of bytes written.
  size_t write(const uint8_t *buf, size_t len) override;

private:
  HardwareSerial _serial;
  uint8_t _txPin, _rxPin;
  uint32_t _baud;
  size_t _rxBufferSize;
  size_t _txBufferSize;
};
