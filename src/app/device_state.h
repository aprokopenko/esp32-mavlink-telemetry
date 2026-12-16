#pragma once
// State of the device. Owner: app_task (the only writer). Other tasks read a copy: deviceState().

#include <stdint.h>

#include "settings.h"
#include "time_anchor.h"

struct DeviceState {
  Settings settings;       // read at start; not changed yet
  StartCounters counters;  // boot number of this start; session = the current session (new after a resume)
  bool logPaused;          // BOOT button / web; not kept after a restart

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
