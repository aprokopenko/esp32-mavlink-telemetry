#include "event_bus.h"

bool EventBus::begin(size_t depth) {
  if (_queue == nullptr) _queue = xQueueCreate(depth, sizeof(DeviceEvent));
  return _queue != nullptr;
}

bool EventBus::post(const DeviceEvent& ev) {
  if (xQueueSend(_queue, &ev, 0) == pdTRUE) return true;
  _drops = _drops + 1;  // not atomic: a lost increment only makes the counter a bit low
  return false;
}

bool EventBus::wait(DeviceEvent& out, uint32_t timeout_ms) {
  return xQueueReceive(_queue, &out, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}
