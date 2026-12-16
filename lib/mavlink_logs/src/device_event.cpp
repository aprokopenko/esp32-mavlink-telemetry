#include "device_event.h"

const char* deviceEventTypeName(DeviceEventType type) {
  switch (type) {
    case DeviceEventType::LINK_UP: return "link_up";
    case DeviceEventType::LINK_DOWN: return "link_down";
    case DeviceEventType::ARMED: return "armed";
    case DeviceEventType::DISARMED: return "disarmed";
    case DeviceEventType::MODE_CHANGED: return "mode_changed";
    case DeviceEventType::FC_TIME: return "fc_time";
    case DeviceEventType::BROWSER_TIME: return "browser_time";
    case DeviceEventType::COMMAND: return "command";
  }
  return "?";
}

const char* deviceCommandName(DeviceCommand cmd) {
  switch (cmd) {
    case DeviceCommand::LOG_PAUSE_TOGGLE: return "log_pause_toggle";
    case DeviceCommand::LOG_PAUSE: return "log_pause";
    case DeviceCommand::LOG_RESUME: return "log_resume";
    case DeviceCommand::LOG_PRINT_FILES: return "log_print_files";
    case DeviceCommand::LOG_DELETE_SESSION: return "log_delete_session";
    case DeviceCommand::LOG_DELETE_ALL: return "log_delete_all";
  }
  return "?";
}
