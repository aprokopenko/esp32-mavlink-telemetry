#pragma once
// One received MAVLink 2 packet with the receive time.

#include <stdint.h>

#include "mav.h"

struct Frame {
  uint64_t t_us;          // ESP time (esp_timer_get_time) of the UART read that gave the frame
  mavlink_message_t msg;  // decoded packet: sysid, compid, msgid, seq, payload
};

// Read side of a frame stream. Each stream consumer gets its own FrameSource (own cursor in the FrameRing).
class FrameSource {
public:
  virtual ~FrameSource() = default;
  // Get the next frame. Does not block. Returns false when there is no new frame.
  virtual bool next(Frame& out) = 0;
  // Frames that this reader did not get (written over before it read them).
  virtual uint64_t lost() const = 0;
};
