#include "fc_state_monitor.h"

#include "time_anchor.h"

void FcStateMonitor::onFrame(const Frame& f) {
  if (f.msg.msgid == MAVLINK_MSG_ID_HEARTBEAT) {
    onHeartbeat(f);
  } else if (f.msg.msgid == MAVLINK_MSG_ID_SYSTEM_TIME) {
    onSystemTime(f);
  }
}

void FcStateMonitor::onHeartbeat(const Frame& f) {
  mavlink_heartbeat_t hb;
  mavlink_msg_heartbeat_decode(&f.msg, &hb);
  if (hb.autopilot == MAV_AUTOPILOT_INVALID || hb.type == MAV_TYPE_GCS) return;

  const bool armed = (hb.base_mode & MAV_MODE_FLAG_SAFETY_ARMED) != 0;

  if (!_up) {
    _up = true;
    _timeSent = false;
    _sysid = static_cast<uint8_t>(f.msg.sysid);
    _compid = f.msg.compid;
    _mavType = hb.type;
    _autopilot = hb.autopilot;
    _armed = armed;
    _mode = hb.custom_mode;
    _lastUs = f.t_us;
    DeviceEvent ev{};
    ev.type = DeviceEventType::LINK_UP;
    ev.t_us = f.t_us;
    ev.data.link = linkData();
    emit(ev);
    return;
  }

  // While the link is up, the FC is fixed.
  if (f.msg.sysid != _sysid || f.msg.compid != _compid) return;
  _lastUs = f.t_us;

  if (hb.custom_mode != _mode) {
    DeviceEvent ev{};
    ev.type = DeviceEventType::MODE_CHANGED;
    ev.t_us = f.t_us;
    ev.data.mode = {_mode, hb.custom_mode};
    _mode = hb.custom_mode;
    emit(ev);
  }
  if (armed != _armed) {
    DeviceEvent ev{};
    ev.type = armed ? DeviceEventType::ARMED : DeviceEventType::DISARMED;
    ev.t_us = f.t_us;
    ev.data.mode = {_mode, _mode};
    _armed = armed;
    emit(ev);
  }
}

void FcStateMonitor::onSystemTime(const Frame& f) {
  if (!_up || _timeSent) return;
  if (f.msg.sysid != _sysid || f.msg.compid != _compid) return;

  mavlink_system_time_t st;
  mavlink_msg_system_time_decode(&f.msg, &st);
  const uint64_t utc_ms = st.time_unix_usec / 1000;
  if (utc_ms < TIME_ANCHOR_MIN_UTC_MS) return;  // no GPS time yet: wait for a valid one

  _timeSent = true;
  DeviceEvent ev{};
  ev.type = DeviceEventType::FC_TIME;
  ev.t_us = f.t_us;
  ev.data.fcTime.utc_ms = utc_ms;
  emit(ev);
}

void FcStateMonitor::poll(uint64_t now_us) {
  if (!_up || now_us < _lastUs + _timeoutUs) return;

  _up = false;
  DeviceEvent ev{};
  ev.type = DeviceEventType::LINK_DOWN;
  ev.t_us = now_us;
  ev.data.link = linkData();
  emit(ev);
}

bool FcStateMonitor::nextEvent(DeviceEvent& out) {
  if (_count == 0) return false;
  out = _pending[_head];
  _head = (_head + 1) % PENDING_MAX;
  _count--;
  return true;
}

DeviceEvent::Link FcStateMonitor::linkData() const {
  return DeviceEvent::Link{_sysid, _compid, _mavType, _autopilot, _armed, _mode};
}

void FcStateMonitor::emit(const DeviceEvent& ev) {
  if (_count == PENDING_MAX) {
    _overflow++;
    return;
  }
  _pending[(_head + _count) % PENDING_MAX] = ev;
  _count++;
}
