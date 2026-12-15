#include "frame_queue.h"

#include <esp_heap_caps.h>

bool FrameQueue::begin(size_t depth) {
  if (_queue != nullptr) return true;
  // Frames are ~300 bytes each: keep the queue storage in PSRAM.
  StaticQueue_t* ctrl = static_cast<StaticQueue_t*>(
    heap_caps_malloc(sizeof(StaticQueue_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
  );
  uint8_t* storage = static_cast<uint8_t*>(
    heap_caps_malloc(depth * sizeof(Frame), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
  );
  if (ctrl == nullptr || storage == nullptr) {
    heap_caps_free(ctrl);
    heap_caps_free(storage);
    return false;
  }
  _queue = xQueueCreateStatic(depth, sizeof(Frame), storage, ctrl);
  return _queue != nullptr;
}

bool FrameQueue::push(const Frame& f) {
  if (_queue == nullptr || xQueueSend(_queue, &f, 0) != pdTRUE) {
    _drops = _drops + 1;
    return false;
  }
  return true;
}

bool FrameQueue::next(Frame& out, uint32_t timeout_ms) {
  if (_queue == nullptr) return false;
  return xQueueReceive(_queue, &out, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}
