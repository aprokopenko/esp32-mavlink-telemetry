#pragma once
// Time anchor of a session: one pair utc_ms <-> t_us. The board has no RTC, so a session gets its
// real time from an anchor. With it, any t_us of the session converts to UTC.
//
// Sources, from low to high priority:
// - BROWSER: the web page sends the time of the phone / laptop when it opens.
// - FC: SYSTEM_TIME from the FC with a valid time_unix_usec. The FC gets it from GPS (or from a GCS).
// A higher source replaces a lower one. The same source does not replace itself: SYSTEM_TIME comes
// each second, and the first anchor is good enough (ESP clock drift is ~20 ppm = ~40 ms in 30 min).

#include <stdint.h>

enum class TimeSource : uint8_t { NONE, BROWSER, FC };

// Times before 2024-01-01 are not valid: no GPS fix (time_unix_usec = 0) or a wrong clock.
constexpr uint64_t TIME_ANCHOR_MIN_UTC_MS = 1704067200000ULL;

const char* timeSourceName(TimeSource src);  // "none", "browser", "fc"

class TimeAnchor {
public:
  // Returns true when the anchor changed: the caller writes it to meta.txt and events.csv.
  bool offer(TimeSource src, uint64_t utc_ms, uint64_t t_us);

  bool valid() const { return _source != TimeSource::NONE; }
  TimeSource source() const { return _source; }
  uint64_t utcMs() const { return _utcMs; }
  uint64_t tUs() const { return _tUs; }

  // UTC of a t_us of this session. t_us can be before the anchor. Returns 0 when there is no anchor.
  uint64_t toUtcMs(uint64_t t_us) const;

private:
  TimeSource _source = TimeSource::NONE;
  uint64_t _utcMs = 0;
  uint64_t _tUs = 0;
};
