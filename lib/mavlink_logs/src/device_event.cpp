#include "device_event.h"

const char* deviceEventTypeName(DeviceEventType type) {
  switch (type) {
    case DeviceEventType::LINK_UP: return "link_up";
    case DeviceEventType::LINK_DOWN: return "link_down";
    case DeviceEventType::ARMED: return "armed";
    case DeviceEventType::DISARMED: return "disarmed";
    case DeviceEventType::MODE_CHANGED: return "mode_changed";
    case DeviceEventType::FC_TIME: return "fc_time";
    case DeviceEventType::COMMAND: return "command";
  }
  return "?";
}
