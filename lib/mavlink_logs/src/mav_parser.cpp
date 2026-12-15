#include "mav_parser.h"

bool MavParser::push(uint8_t c, mavlink_message_t& out) {
  _stats.bytes++;

  // r_message = nullptr: the library does not write to out. We copy _rx only for a good frame.
  const uint8_t res = mavlink_frame_char_buffer(&_rx, &_status, c, nullptr, nullptr);

  if (res == MAVLINK_FRAMING_INCOMPLETE) return false;

  if (res == MAVLINK_FRAMING_BAD_CRC || res == MAVLINK_FRAMING_BAD_SIGNATURE) {
    // An unknown msgid always gives a bad CRC: the parser has no CRC_EXTRA for it.
    if (mavlink_get_msg_entry(_rx.msgid) == nullptr) {
      _stats.unknown_msgid++;
    } else {
      _stats.crc_errors++;
    }
    // Same recovery as mavlink_parse_char_buffer(): the bad byte can be the start of the next frame.
    _status.msg_received = MAVLINK_FRAMING_INCOMPLETE;
    _status.parse_state = MAVLINK_PARSE_STATE_IDLE;
    if (c == MAVLINK_STX) {
      _status.parse_state = MAVLINK_PARSE_STATE_GOT_STX;
      _rx.len = 0;
      mavlink_start_checksum(&_rx);
    }
    return false;
  }

  // MAVLINK_FRAMING_OK
  if (_rx.magic != MAVLINK_STX) {
    _stats.v1_ignored++;
    return false;
  }

  checkSeq(_rx);
  _stats.frames++;
  out = _rx;
  return true;
}

void MavParser::checkSeq(const mavlink_message_t& msg) {
  for (size_t i = 0; i < _sourceCount; ++i) {
    Source& s = _sources[i];
    if (s.sysid == msg.sysid && s.compid == msg.compid) {
      // seq is 8 bit and wraps: 255 -> 0 is not a gap.
      const uint8_t gap = static_cast<uint8_t>(msg.seq - s.lastSeq - 1);
      _stats.seq_lost += gap;
      s.lastSeq = msg.seq;
      return;
    }
  }

  if (_sourceCount < MAX_SOURCES) {
    _sources[_sourceCount++] = {static_cast<uint8_t>(msg.sysid), msg.compid, msg.seq};
  } else {
    _stats.sources_overflow++;
  }
}
