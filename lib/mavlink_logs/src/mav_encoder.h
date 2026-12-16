#pragma once
// Outgoing MAVLink 2 frames: message -> bytes on the line.
//
// The MAVLink pack functions (mavlink_msg_*_pack) take seq from a global channel status. When more than
// one task packs messages, this is a data race. So a producer only fills msgid + payload
// (mavMessage()), and the one sender (fc_link_task) gives it to MavEncoder: it sets sysid, compid,
// seq and CRC from its own state.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "mav.h"

// A message with msgid and payload only. The other fields are set by MavEncoder::encode().
// T is the payload struct of this msgid (for example mavlink_heartbeat_t).
template <typename T>
mavlink_message_t mavMessage(uint32_t msgid, const T& payload) {
  static_assert(sizeof(T) <= MAVLINK_MAX_PAYLOAD_LEN, "payload is too long");
  mavlink_message_t msg;
  // The payload after sizeof(T) must be zero: MAVLink 2 trims the zero bytes at the end.
  memset(&msg, 0, sizeof(msg));
  msg.msgid = msgid;
  msg.len = sizeof(T);  // full payload: *_decode() works before encode(); encode() trims it
  memcpy(_MAV_PAYLOAD_NON_CONST(&msg), &payload, sizeof(T));
  return msg;
}

class MavEncoder {
public:
  MavEncoder(uint8_t sysid, uint8_t compid) : _sysid(sysid), _compid(compid) {}

  // Sets sysid, compid, seq and CRC of msg and writes the frame to out.
  // out must have MAVLINK_MAX_PACKET_LEN bytes.
  // Returns the frame length. 0: msgid is not in the dialect (msg is not changed, seq is not used).
  size_t encode(mavlink_message_t& msg, uint8_t* out);

  uint8_t sysid() const { return _sysid; }
  uint8_t compid() const { return _compid; }

private:
  uint8_t _sysid;
  uint8_t _compid;
  mavlink_status_t _status{};  // own seq counter; flags = 0: MAVLink 2, no signing
};
