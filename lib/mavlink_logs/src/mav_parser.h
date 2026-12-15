#pragma once
// MAVLink byte stream -> MAVLink 2 frames, with link statistics.
// Each instance has its own parser state (no global MAVLink channel), so there can be more than one link.

#include <stddef.h>
#include <stdint.h>

#include "mav.h"

// Counters since the parser start. They only increase (wrap at 2^32).
struct ParserStats {
  uint32_t bytes;          // all bytes given to push()
  uint32_t frames;         // good MAVLink 2 frames (push() returned true)
  uint32_t v1_ignored;     // good MAVLink 1 frames: counted, not returned
  uint32_t crc_errors;     // bad CRC or bad signature of a known msgid: noise on the line
  uint32_t unknown_msgid;  // msgid is not in the dialect: the CRC cannot be checked, the frame is dropped
  uint32_t seq_lost;       // frames lost on the line, from seq gaps of each (sysid, compid)
  uint32_t sources_overflow;  // frames from a new (sysid, compid) when the source table is full: no seq check
};

class MavParser {
public:
  static constexpr size_t MAX_SOURCES = 8;

  // Parses one byte. Returns true when out holds a good MAVLink 2 frame.
  bool push(uint8_t c, mavlink_message_t& out);

  const ParserStats& stats() const { return _stats; }

private:
  struct Source {
    uint8_t sysid;
    uint8_t compid;
    uint8_t lastSeq;
  };

  void checkSeq(const mavlink_message_t& msg);

  mavlink_message_t _rx{};
  mavlink_status_t _status{};
  ParserStats _stats{};
  Source _sources[MAX_SOURCES]{};
  size_t _sourceCount = 0;
};
