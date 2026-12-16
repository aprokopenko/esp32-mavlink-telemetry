#pragma once
// FC UART without the Arduino / IDF UART driver.
//
// Why: during a flash erase or write (LittleFS, NVS) the CPU cannot run code from flash, and all
// interrupts that are not in IRAM wait. The IDF UART interrupt of this framework is not in IRAM
// (CONFIG_UART_ISR_IN_IRAM is not set). The hardware RX FIFO (128 bytes) is full after ~22 ms at
// 57600, and a sector erase takes 30..60 ms or more: received bytes were lost.
//
// Here:
// - RX: own interrupt in IRAM moves bytes from the hardware FIFO to a ring in internal RAM.
//   It also runs during flash operations.
// - TX: a ring. read() and write() move bytes from it to the hardware FIFO (no TX interrupt):
//   the FC link task calls read() at least each FC_LINK_POLL_MS, and 128 bytes / 5 ms is more
//   than the line can send.
// - Only one task calls read() and write() (fc_link_task).
// - The object must be in internal RAM (for example a global), because the interrupt reads it.

#include <stddef.h>
#include <stdint.h>

#include "byte_link.h"
#include "esp_intr_alloc.h"
#include "soc/uart_struct.h"

class UartLink : public ByteLink {
public:
  UartLink(uint8_t uartNum, uint8_t txPin, uint8_t rxPin, uint32_t baud, size_t rxBufferSize, size_t txBufferSize);
  bool begin() override;
  // Non-blocking. Returns the number of bytes read (0 when no data).
  size_t read(uint8_t* buf, size_t len) override;
  // All or nothing: returns len, or 0 when the TX ring has not enough free space
  // (a part of a frame on the line is worse than no frame).
  size_t write(const uint8_t* buf, size_t len) override;
  // Hardware FIFO overflows and interrupts with a full RX ring.
  uint32_t rxOverflows() const override;

private:
  static void onInterrupt(void* arg);
  void pumpTx();

  uint8_t _uartNum;
  uint8_t _txPin;
  uint8_t _rxPin;
  uint32_t _baud;

  uart_dev_t* _hw = nullptr;
  intr_handle_t _intr = nullptr;

  // RX ring: the interrupt writes _rxHead, the task writes _rxTail. Empty: head == tail.
  uint8_t* _rxBuf = nullptr;  // internal RAM
  size_t _rxSize;
  size_t _rxHead = 0;
  size_t _rxTail = 0;
  uint32_t _rxOverflows = 0;  // written only by the interrupt

  // TX ring: only the task.
  uint8_t* _txBuf = nullptr;
  size_t _txSize;
  size_t _txHead = 0;
  size_t _txTail = 0;
};
