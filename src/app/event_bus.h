#pragma once
// Event bus: one FreeRTOS queue of DeviceEvent to app_task. app_task is the only reader
// and the only owner of DeviceState. Writers: fc_link_task now; later the web (commands).

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "device_event.h"

class EventBus {
public:
  // Call before the tasks start. Returns false when there is no memory.
  bool begin(size_t depth);

  // Any task. Does not block. false: the queue is full, the event is dropped (counted in drops()).
  bool post(const DeviceEvent& ev);

  // app_task only. Waits for an event not longer than timeout_ms. false: no event.
  bool wait(DeviceEvent& out, uint32_t timeout_ms);

  uint32_t drops() const { return _drops; }

private:
  QueueHandle_t _queue = nullptr;
  volatile uint32_t _drops = 0;
};
