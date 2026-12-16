#pragma once
// State of the FC from the received frames, as events (DeviceEvent):
// - link: HEARTBEAT of the autopilot -> LINK_UP; no HEARTBEAT for the timeout -> LINK_DOWN;
// - armed and flight mode from the HEARTBEAT -> ARMED / DISARMED / MODE_CHANGED;
// - SYSTEM_TIME with a valid UTC -> FC_TIME (one time after each link up).
//
// The FC = the first source that sends a HEARTBEAT with an autopilot (autopilot != INVALID) and is not
// a GCS. Other sources on the line (GCS, companion, the ESP itself routed back) are ignored.
// While the link is up, only this FC is used. After a link down, any autopilot can be the FC.
//
// Use: onFrame() for each frame, poll() each loop; after each of them take all events with nextEvent().

#include <stddef.h>
#include <stdint.h>

#include "device_event.h"
#include "frame.h"

class FcStateMonitor {
public:
  // Events that onFrame() / poll() can give at one time: not more than 2.
  static constexpr size_t PENDING_MAX = 4;

  // Link down when no HEARTBEAT of the FC comes during timeout_ms.
  explicit FcStateMonitor(uint32_t timeout_ms) : _timeoutUs(uint64_t(timeout_ms) * 1000) {}

  void onFrame(const Frame& f);
  // now_us: same clock as Frame::t_us.
  void poll(uint64_t now_us);
  // Takes the oldest event. false: no events.
  bool nextEvent(DeviceEvent& out);

  bool linkUp() const { return _up; }
  // The FC: valid after the first LINK_UP (kept after LINK_DOWN).
  uint8_t fcSysid() const { return _sysid; }
  uint8_t fcCompid() const { return _compid; }
  bool armed() const { return _armed; }
  uint32_t mode() const { return _mode; }
  // Events lost because the caller did not take them (a caller error).
  uint32_t overflow() const { return _overflow; }

private:
  void onHeartbeat(const Frame& f);
  void onSystemTime(const Frame& f);
  DeviceEvent::Link linkData() const;
  void emit(const DeviceEvent& ev);

  uint64_t _timeoutUs;
  bool _up = false;
  uint64_t _lastUs = 0;  // time of the last HEARTBEAT of the FC
  bool _timeSent = false;  // FC_TIME is given in this link up
  uint8_t _sysid = 0;
  uint8_t _compid = 0;
  uint8_t _mavType = 0;
  uint8_t _autopilot = 0;
  bool _armed = false;
  uint32_t _mode = 0;

  DeviceEvent _pending[PENDING_MAX];
  size_t _head = 0;
  size_t _count = 0;
  uint32_t _overflow = 0;
};
