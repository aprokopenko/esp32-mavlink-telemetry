#include "time_anchor.h"

const char* timeSourceName(TimeSource src) {
  switch (src) {
    case TimeSource::NONE: return "none";
    case TimeSource::BROWSER: return "browser";
    case TimeSource::FC: return "fc";
  }
  return "?";
}

bool TimeAnchor::offer(TimeSource src, uint64_t utc_ms, uint64_t t_us) {
  if (src == TimeSource::NONE || utc_ms < TIME_ANCHOR_MIN_UTC_MS) return false;
  if (uint8_t(src) <= uint8_t(_source)) return false;  // same or lower source: keep the anchor
  _source = src;
  _utcMs = utc_ms;
  _tUs = t_us;
  return true;
}

uint64_t TimeAnchor::toUtcMs(uint64_t t_us) const {
  if (!valid()) return 0;
  // Signed difference: t_us can be before the anchor (session start, earlier parts).
  const int64_t deltaUs = int64_t(t_us) - int64_t(_tUs);
  return uint64_t(int64_t(_utcMs) + deltaUs / 1000);
}
