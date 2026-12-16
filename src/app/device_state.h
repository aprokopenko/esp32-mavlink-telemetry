#pragma once
// State of the device. Owner: app_task (the only writer). Other tasks read a copy: deviceState().
// Stage 4 adds the logger state (recording / paused, session, part).

#include <stdint.h>

#include "settings.h"
#include "time_anchor.h"

struct DeviceState {
  Settings settings;       // read at start; not changed yet
  StartCounters counters;  // boot and session numbers of this start

  // FC link and the FC state (from the events of FcStateMonitor).
  bool linkUp;
  uint8_t fcSysid;
  uint8_t fcCompid;
  uint8_t fcMavType;    // MAV_TYPE
  uint8_t fcAutopilot;  // MAV_AUTOPILOT
  bool armed;
  uint32_t mode;  // ArduPilot custom_mode (number only)

  TimeAnchor timeAnchor;  // utc <-> t_us of this session
};
