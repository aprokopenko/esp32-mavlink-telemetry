#include "uart_link.h"

UartLink::UartLink(uint8_t uartNum, uint8_t txPin, uint8_t rxPin, uint32_t baud, size_t rxBufferSize,
                   size_t txBufferSize)
  : _serial(uartNum), _txPin(txPin), _rxPin(rxPin), _baud(baud), _rxBufferSize(rxBufferSize),
    _txBufferSize(txBufferSize) {}

bool UartLink::begin() {
  _serial.setRxBufferSize(_rxBufferSize);
  _serial.setTxBufferSize(_txBufferSize);
  _serial.begin(_baud, SERIAL_8N1, _rxPin, _txPin);

  return bool(_serial);
}

size_t UartLink::read(uint8_t *buf, size_t len) {
  if (!_serial) {
    return 0;
  }

  return _serial.read(buf, len);
}

size_t UartLink::write(const uint8_t *buf, size_t len) {
  if (!_serial) {
    return 0;
  }

  return _serial.write(buf, len);
}
