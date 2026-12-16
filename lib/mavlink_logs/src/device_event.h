#pragma once
// One event of the device. All events go through one event bus to app_task (the owner of DeviceState).
// app_task gives them to the session logger (it uses LINK_UP, the time events and the log commands).

#include <stdint.h>

enum class DeviceEventType : uint8_t {
  LINK_UP,       // first HEARTBEAT of the FC (data.link)
  LINK_DOWN,     // no HEARTBEAT of the FC for the timeout (data.link: the last FC)
  ARMED,         // data.mode.to = mode at the arm
  DISARMED,      // data.mode.to = mode at the disarm
  MODE_CHANGED,  // data.mode: ArduPilot custom_mode numbers (names depend on the vehicle type)
  FC_TIME,       // first valid SYSTEM_TIME after link up (data.time); t_us = time of that frame
  BROWSER_TIME,  // time of the web browser (data.time); t_us = time of the HTTP request
  COMMAND,       // control command (data.command): BOOT button, web
};

enum class DeviceCommand : uint8_t {
  LOG_PAUSE_TOGGLE,  // from the button; app_task changes it to LOG_PAUSE or LOG_RESUME
  LOG_PAUSE,         // close the session, ignore the frames
  LOG_RESUME,        // start a new session (data.command.session)
  LOG_PRINT_FILES,   // diagnostic: print the files of the session to Serial
  LOG_DELETE_SESSION,  // delete the folder of data.command.session (not the current session)
  LOG_DELETE_ALL,      // app_task: pause, delete all sessions, then resume when it was not paused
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
  struct UtcTime {
    uint64_t utc_ms;
  };
  struct Command {
    DeviceCommand id;
    uint32_t session;  // LOG_RESUME after app_task: the new session; LOG_DELETE_SESSION: the session to delete
  };
  union Data {
    Link link;
    Mode mode;
    UtcTime time;
    Command command;
  } data;
};

// "link_up", "link_down", "armed", "disarmed", "mode_changed", "fc_time", "browser_time", "command".
const char* deviceEventTypeName(DeviceEventType type);

// "log_pause_toggle", "log_pause", "log_resume", "log_print_files", "log_delete_session", "log_delete_all".
const char* deviceCommandName(DeviceCommand cmd);
