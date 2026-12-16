#pragma once
// Requests the rates of the rate table from the FC: MAV_CMD_SET_MESSAGE_INTERVAL for each message.
// ArduPilot sends a message at this interval also when its MAVn_* stream group is 0.
// ArduPilot forgets the intervals when it reboots, so the caller starts a new run after each link up.
//
// One command at a time: COMMAND_ACK has no message id, so with one command in flight the ACK
// can be matched. A command without ACK is sent again (confirmation + 1), not more than maxAttempts
// times. ~20 messages take ~1 s.
//
// Use (FC link task): start() on link up, stop() on link down, onFrame() for each frame,
// poll() each loop: when it returns true, send out.

#include <stddef.h>
#include <stdint.h>

#include "mav.h"
#include "stream_rate_source.h"

class StreamRequester {
public:
  static constexpr size_t MAX_ENTRIES = 64;  // more messages in the table are not requested

  enum class State : uint8_t {
    PENDING,   // not done in this run
    OK,        // MAV_RESULT_ACCEPTED
    REJECTED,  // other MAV_RESULT (see result())
    NO_ACK,    // no COMMAND_ACK after all attempts
  };

  struct Summary {
    size_t ok;
    size_t rejected;
    size_t noAck;
  };

  // selfSysid: our sysid; an ACK for another system (a GCS command) is not ours.
  StreamRequester(const StreamRateSource& rates, uint8_t selfSysid, uint32_t ackTimeoutMs, uint8_t maxAttempts);

  // A new run for all messages of the table, from the first. Stops a run in progress.
  void start(uint8_t targetSysid, uint8_t targetCompid);
  void stop();

  // Call for each received frame: takes the COMMAND_ACK of the current command.
  void onFrame(const mavlink_message_t& msg);

  // true: out holds a command to send now (msgid + payload only, see mavMessage()).
  bool poll(uint32_t now_ms, mavlink_message_t& out);

  bool running() const { return _running; }
  // true one time after the run ends (all messages are done). Then the caller prints the results.
  bool takeFinished();

  // Results of the last run. i < entryCount().
  size_t entryCount() const { return _count; }
  StreamRate entry(size_t i) const { return _rates.at(i); }
  State state(size_t i) const { return _states[i]; }
  uint8_t result(size_t i) const { return _results[i]; }  // MAV_RESULT, for REJECTED
  Summary summary() const;

private:
  void next();

  const StreamRateSource& _rates;
  uint8_t _selfSysid;
  uint32_t _ackTimeoutMs;
  uint8_t _maxAttempts;

  uint8_t _targetSysid = 0;
  uint8_t _targetCompid = 0;
  bool _running = false;
  bool _finished = false;
  size_t _count = 0;
  size_t _index = 0;       // current message
  uint8_t _attempt = 0;    // sends of the current message
  bool _waiting = false;   // the current command is sent, no ACK yet
  uint32_t _sentMs = 0;
  State _states[MAX_ENTRIES];
  uint8_t _results[MAX_ENTRIES];
};

const char* streamRequestStateName(StreamRequester::State s);  // "pending", "ok", "rejected", "no ack"
