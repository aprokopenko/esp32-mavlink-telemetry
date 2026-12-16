#pragma once
// State of the FC from the received frames. Now: the link (HEARTBEAT of the autopilot).
// Stage 3c adds: armed, flight mode, SYSTEM_TIME.
//
// The FC = the first source that sends a HEARTBEAT with an autopilot (autopilot != INVALID) and is not
// a GCS. Other HEARTBEATs on the line (GCS, companion, the ESP itself routed back) are ignored.
// While the link is up, only this FC keeps the link up. After a link down, any autopilot can be the FC.

#include <stdint.h>

#include "mav.h"

class FcStateMonitor {
public:
  enum class Change : uint8_t { NONE, LINK_UP, LINK_DOWN };

  // Link down when no HEARTBEAT of the FC comes during timeout_ms.
  explicit FcStateMonitor(uint32_t timeout_ms) : _timeoutMs(timeout_ms) {}

  // Call for each received frame.
  void onFrame(const mavlink_message_t& msg, uint32_t now_ms);

  // Call often (each loop of the FC link task). Returns the change since the last call.
  Change poll(uint32_t now_ms);

  bool linkUp() const { return _up; }
  // FC address and HEARTBEAT fields. Valid after the first LINK_UP (kept after LINK_DOWN).
  uint8_t fcSysid() const { return _sysid; }
  uint8_t fcCompid() const { return _compid; }
  uint8_t fcType() const { return _type; }            // MAV_TYPE
  uint8_t fcAutopilot() const { return _autopilot; }  // MAV_AUTOPILOT

private:
  uint32_t _timeoutMs;
  bool _up = false;
  bool _seen = false;        // a HEARTBEAT of the FC came; _lastMs is valid
  uint32_t _lastMs = 0;      // time of the last HEARTBEAT of the FC
  uint8_t _sysid = 0;
  uint8_t _compid = 0;
  uint8_t _type = 0;
  uint8_t _autopilot = 0;
};
