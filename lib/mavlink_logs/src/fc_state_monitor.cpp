#include "fc_state_monitor.h"

void FcStateMonitor::onFrame(const mavlink_message_t& msg, uint32_t now_ms) {
  if (msg.msgid != MAVLINK_MSG_ID_HEARTBEAT) return;

  mavlink_heartbeat_t hb;
  mavlink_msg_heartbeat_decode(&msg, &hb);
  if (hb.autopilot == MAV_AUTOPILOT_INVALID || hb.type == MAV_TYPE_GCS) return;

  // While the link is up, the FC is fixed: another autopilot on the line does not keep the link up.
  if (_up && (msg.sysid != _sysid || msg.compid != _compid)) return;

  _sysid = static_cast<uint8_t>(msg.sysid);
  _compid = msg.compid;
  _type = hb.type;
  _autopilot = hb.autopilot;
  _lastMs = now_ms;
  _seen = true;
}

FcStateMonitor::Change FcStateMonitor::poll(uint32_t now_ms) {
  // Unsigned difference: correct when the millisecond counter wraps.
  const bool fresh = _seen && (now_ms - _lastMs) < _timeoutMs;

  if (fresh && !_up) {
    _up = true;
    return Change::LINK_UP;
  }
  if (!fresh && _up) {
    _up = false;
    _seen = false;
    return Change::LINK_DOWN;
  }
  return Change::NONE;
}
