#pragma once
// Long loops over the flash (folder lists, ZIP, deletes) can take seconds. Each `every` steps the
// task sleeps 1 tick: lower tasks run too, also IDLE (else the task watchdog resets the board).

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdint.h>

class LoopYield {
public:
  explicit LoopYield(uint32_t every) : _every(every) {}
  void step() {
    if (++_count % _every == 0) vTaskDelay(1);
  }

private:
  uint32_t _every;
  uint32_t _count = 0;
};
