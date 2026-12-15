#pragma once
// One received MAVLink 2 packet with the receive time.

#include <stdint.h>

#include "mav.h"

struct Frame {
  uint64_t t_us;          // ESP time (esp_timer_get_time) when the last byte came
  mavlink_message_t msg;  // decoded packet: sysid, compid, msgid, seq, payload
};

// Read side of a frame stream. Each sink gets its own FrameSource.
// Now: a FreeRTOS queue (one reader). Later: a ring buffer with one cursor for each reader.
class FrameSource {
 public:
  virtual ~FrameSource() = default;
  // Get the next frame. Returns false when no frame comes in timeout_ms.
  virtual bool next(Frame& out, uint32_t timeout_ms) = 0;
};
