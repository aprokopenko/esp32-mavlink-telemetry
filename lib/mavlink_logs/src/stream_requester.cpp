#include "stream_requester.h"

#include "mav_encoder.h"

StreamRequester::StreamRequester(const StreamRateSource& rates, uint8_t selfSysid, uint32_t ackTimeoutMs,
                                 uint8_t maxAttempts)
    : _rates(rates), _selfSysid(selfSysid), _ackTimeoutMs(ackTimeoutMs), _maxAttempts(maxAttempts) {}

void StreamRequester::start(uint8_t targetSysid, uint8_t targetCompid) {
  _targetSysid = targetSysid;
  _targetCompid = targetCompid;
  _count = _rates.count() < MAX_ENTRIES ? _rates.count() : MAX_ENTRIES;
  for (size_t i = 0; i < _count; ++i) {
    _states[i] = State::PENDING;
    _results[i] = 0;
  }
  _index = 0;
  _attempt = 0;
  _waiting = false;
  _finished = false;
  _running = true;
}

void StreamRequester::stop() {
  _running = false;
  _waiting = false;
}

void StreamRequester::next() {
  _index++;
  _attempt = 0;
  _waiting = false;
}

void StreamRequester::onFrame(const mavlink_message_t& msg) {
  if (!_waiting || msg.msgid != MAVLINK_MSG_ID_COMMAND_ACK) return;
  if (msg.sysid != _targetSysid || msg.compid != _targetCompid) return;

  mavlink_command_ack_t ack;
  mavlink_msg_command_ack_decode(&msg, &ack);
  if (ack.command != MAV_CMD_SET_MESSAGE_INTERVAL) return;
  // 0 = the FC did not fill the target (old firmware): accept.
  if (ack.target_system != 0 && ack.target_system != _selfSysid) return;
  if (ack.result == MAV_RESULT_IN_PROGRESS) return;

  _states[_index] = (ack.result == MAV_RESULT_ACCEPTED) ? State::OK : State::REJECTED;
  _results[_index] = ack.result;
  next();
}

bool StreamRequester::poll(uint32_t now_ms, mavlink_message_t& out) {
  if (!_running) return false;

  if (_waiting) {
    if (now_ms - _sentMs < _ackTimeoutMs) return false;
    if (_attempt >= _maxAttempts) {
      _states[_index] = State::NO_ACK;
      next();
    }
  }

  if (_index >= _count) {
    _running = false;
    _finished = true;
    return false;
  }

  const StreamRate r = _rates.at(_index);
  mavlink_command_long_t cmd{};
  cmd.target_system = _targetSysid;
  cmd.target_component = _targetCompid;
  cmd.command = MAV_CMD_SET_MESSAGE_INTERVAL;
  cmd.confirmation = _attempt;  // 0 for the first send, +1 for each repeat
  cmd.param1 = static_cast<float>(r.msgid);
  cmd.param2 = 1e6f / r.hz;  // interval, us
  // param7 = 0: the FC sends the stream to its default address.
  out = mavMessage(MAVLINK_MSG_ID_COMMAND_LONG, cmd);

  _attempt++;
  _waiting = true;
  _sentMs = now_ms;
  return true;
}

bool StreamRequester::takeFinished() {
  const bool f = _finished;
  _finished = false;
  return f;
}

StreamRequester::Summary StreamRequester::summary() const {
  Summary s{0, 0, 0};
  for (size_t i = 0; i < _count; ++i) {
    if (_states[i] == State::OK) s.ok++;
    if (_states[i] == State::REJECTED) s.rejected++;
    if (_states[i] == State::NO_ACK) s.noAck++;
  }
  return s;
}

const char* streamRequestStateName(StreamRequester::State s) {
  switch (s) {
    case StreamRequester::State::PENDING: return "pending";
    case StreamRequester::State::OK: return "ok";
    case StreamRequester::State::REJECTED: return "rejected";
    case StreamRequester::State::NO_ACK: return "no ack";
  }
  return "?";
}
