#pragma once
// Lock (lib/mavlink_logs) on a FreeRTOS mutex. Mutex, not a spinlock: the copies under the lock are
// ~300 bytes, and a mutex has priority inheritance (the low-priority reader does not block the FC link).

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "lock.h"

class RtosLock : public Lock {
public:
  // Call before the tasks start. Returns false when there is no memory.
  bool begin() {
    if (_mutex == nullptr) _mutex = xSemaphoreCreateMutexStatic(&_buf);
    return _mutex != nullptr;
  }
  void lock() override { xSemaphoreTake(_mutex, portMAX_DELAY); }
  void unlock() override { xSemaphoreGive(_mutex); }

private:
  StaticSemaphore_t _buf;
  SemaphoreHandle_t _mutex = nullptr;
};
