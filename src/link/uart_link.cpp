#include "uart_link.h"

#include <Arduino.h>

#include "config.h"
#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "hal/uart_ll.h"
#include "soc/uart_periph.h"

namespace {

// Bits of one 8N1 symbol: start + 8 data + stop. The RX timeout register is in bit times.
constexpr uint32_t UART_SYMBOL_BITS = 10;

constexpr uint32_t RX_INTERRUPTS = UART_INTR_RXFIFO_FULL | UART_INTR_RXFIFO_TOUT | UART_INTR_RXFIFO_OVF;

// Ring index after i. Always inline: the interrupt must not call code in flash.
__attribute__((always_inline)) inline size_t ringNext(size_t i, size_t size) { return i + 1 == size ? 0 : i + 1; }

}  // namespace

UartLink::UartLink(uint8_t uartNum, uint8_t txPin, uint8_t rxPin, uint32_t baud, size_t rxBufferSize,
                   size_t txBufferSize)
  : _uartNum(uartNum), _txPin(txPin), _rxPin(rxPin), _baud(baud), _rxSize(rxBufferSize), _txSize(txBufferSize) {}

bool UartLink::begin() {
  if (_hw != nullptr) return true;

  // Internal RAM: the interrupt also runs when the cache (and so PSRAM) is off.
  _rxBuf = static_cast<uint8_t*>(heap_caps_malloc(_rxSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  _txBuf = static_cast<uint8_t*>(heap_caps_malloc(_txSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (_rxBuf == nullptr || _txBuf == nullptr) {
    log_e("UART%u: no memory for the rings", _uartNum);
    return false;
  }

  // The IDF functions only set the hardware (clock, format, pins). The IDF driver is not installed.
  const uart_port_t port = static_cast<uart_port_t>(_uartNum);
  uart_config_t cfg{};
  cfg.baud_rate = static_cast<int>(_baud);
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_DEFAULT;
  if (uart_param_config(port, &cfg) != ESP_OK) {
    log_e("UART%u: config failed", _uartNum);
    return false;
  }
  if (uart_set_pin(port, _txPin, _rxPin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
    log_e("UART%u: pins failed", _uartNum);
    return false;
  }

  uart_dev_t* hw = UART_LL_GET_HW(_uartNum);
  uart_ll_disable_intr_mask(hw, UART_LL_INTR_MASK);
  uart_ll_clr_intsts_mask(hw, UART_LL_INTR_MASK);
  uart_ll_rxfifo_rst(hw);
  uart_ll_txfifo_rst(hw);
  uart_ll_set_rxfifo_full_thr(hw, FC_RX_FIFO_THRESHOLD);
  uart_ll_set_rx_tout(hw, FC_RX_TIMEOUT_SYMBOLS * UART_SYMBOL_BITS);
  _hw = hw;

  // ESP_INTR_FLAG_IRAM: the handler runs during flash operations (esp_intr_alloc checks that it is in IRAM).
  const esp_err_t err =
    esp_intr_alloc(uart_periph_signal[_uartNum].irq, ESP_INTR_FLAG_IRAM, &UartLink::onInterrupt, this, &_intr);
  if (err != ESP_OK) {
    log_e("UART%u: interrupt alloc failed: %s", _uartNum, esp_err_to_name(err));
    _hw = nullptr;
    return false;
  }
  uart_ll_ena_intr_mask(hw, RX_INTERRUPTS);
  return true;
}

// Only inline code here (uart_ll_* are always inline): no calls to flash.
void IRAM_ATTR UartLink::onInterrupt(void* arg) {
  UartLink* self = static_cast<UartLink*>(arg);
  uart_dev_t* hw = self->_hw;
  const uint32_t status = uart_ll_get_intsts_mask(hw);

  bool lost = (status & UART_INTR_RXFIFO_OVF) != 0;
  size_t head = self->_rxHead;
  const size_t tail = __atomic_load_n(&self->_rxTail, __ATOMIC_ACQUIRE);
  for (uint32_t count = uart_ll_get_rxfifo_len(hw); count > 0; --count) {
    uint8_t b;
    uart_ll_read_rxfifo(hw, &b, 1);
    const size_t next = ringNext(head, self->_rxSize);
    if (next == tail) {
      lost = true;  // ring full: the byte is lost
      continue;
    }
    self->_rxBuf[head] = b;
    head = next;
  }
  __atomic_store_n(&self->_rxHead, head, __ATOMIC_RELEASE);
  if (lost) __atomic_store_n(&self->_rxOverflows, self->_rxOverflows + 1, __ATOMIC_RELAXED);

  uart_ll_clr_intsts_mask(hw, status);
}

size_t UartLink::read(uint8_t* buf, size_t len) {
  if (_hw == nullptr) return 0;
  pumpTx();

  const size_t head = __atomic_load_n(&_rxHead, __ATOMIC_ACQUIRE);
  size_t tail = _rxTail;
  size_t n = 0;
  while (n < len && tail != head) {
    buf[n++] = _rxBuf[tail];
    tail = ringNext(tail, _rxSize);
  }
  __atomic_store_n(&_rxTail, tail, __ATOMIC_RELEASE);
  return n;
}

size_t UartLink::write(const uint8_t* buf, size_t len) {
  if (_hw == nullptr) return 0;

  const size_t used = _txHead >= _txTail ? _txHead - _txTail : _txSize - _txTail + _txHead;
  const size_t free = _txSize - 1 - used;
  if (len > free) {
    pumpTx();
    return 0;
  }
  for (size_t i = 0; i < len; ++i) {
    _txBuf[_txHead] = buf[i];
    _txHead = ringNext(_txHead, _txSize);
  }
  pumpTx();
  return len;
}

uint32_t UartLink::rxOverflows() const { return __atomic_load_n(&_rxOverflows, __ATOMIC_RELAXED); }

void UartLink::pumpTx() {
  for (uint32_t space = uart_ll_get_txfifo_len(_hw); space > 0 && _txTail != _txHead; --space) {
    uart_ll_write_txfifo(_hw, &_txBuf[_txTail], 1);
    _txTail = ringNext(_txTail, _txSize);
  }
}
