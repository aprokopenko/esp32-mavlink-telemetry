#pragma once
// Frame transport from fc_link_task to the sinks.
// Now: a FreeRTOS queue with one reader.
// Later: a ring buffer in PSRAM with one cursor for each reader. The sink code does not change,
// because the sinks use only the FrameSource interface.

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "frame.h"

class FrameQueue : public FrameSource {
 public:
  bool begin(size_t depth);

  // Writer side (fc_link_task). Does not block. Returns false and counts a drop when the queue is full.
  bool push(const Frame& f);

  // Reader side.
  bool next(Frame& out, uint32_t timeout_ms) override;

  uint32_t drops() const { return _drops; }

 private:
  QueueHandle_t _queue = nullptr;
  volatile uint32_t _drops = 0;
};
