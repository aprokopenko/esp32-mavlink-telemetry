#pragma once
// One event of the device. All events go through one event bus to app_task (the owner of DeviceState).
// app_task gives them to the session logger (now it uses LINK_UP and FC_TIME).

#include <stdint.h>

enum class DeviceEventType : uint8_t {
  LINK_UP,       // first HEARTBEAT of the FC (data.link)
  LINK_DOWN,     // no HEARTBEAT of the FC for the timeout (data.link: the last FC)
  ARMED,         // data.mode.to = mode at the arm
  DISARMED,      // data.mode.to = mode at the disarm
  MODE_CHANGED,  // data.mode: ArduPilot custom_mode numbers (names depend on the vehicle type)
  FC_TIME,       // first valid SYSTEM_TIME after link up (data.fcTime); t_us = time of that frame
  COMMAND,       // reserved: control commands (web, stage 5)
};

struct DeviceEvent {
  DeviceEventType type;
  uint64_t t_us;  // ESP time of the event (esp_timer_get_time), same clock as Frame::t_us

  struct Link {
    uint8_t sysid;
    uint8_t compid;
    uint8_t mavType;    // MAV_TYPE
    uint8_t autopilot;  // MAV_AUTOPILOT
    bool armed;         // state at LINK_UP
    uint32_t mode;      // custom_mode at LINK_UP
  };
  struct Mode {
    uint32_t from;
    uint32_t to;
  };
  struct FcTime {
    uint64_t utc_ms;
  };
  union Data {
    Link link;
    Mode mode;
    FcTime fcTime;
  } data;
};

// "link_up", "link_down", "armed", "disarmed", "mode_changed", "fc_time", "command".
const char* deviceEventTypeName(DeviceEventType type);
