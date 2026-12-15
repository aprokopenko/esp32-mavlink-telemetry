#include "rate_limiter.h"

uint32_t RateLimiter::periodFor(uint32_t msgid) const {
  float hz = _defaultHz;
  for (size_t i = 0; i < _ruleCount; ++i) {
    if (_rules[i].msgid == msgid) {
      hz = _rules[i].max_hz;
      break;
    }
  }
  return hz > 0.0f ? uint32_t(1e6f / hz) : 0;
}

bool RateLimiter::accept(uint8_t sysid, uint8_t compid, uint32_t msgid, uint64_t t_us) {
  Key* k = nullptr;
  for (size_t i = 0; i < _keyCount; ++i) {
    if (_keys[i].msgid == msgid && _keys[i].sysid == sysid && _keys[i].compid == compid) {
      k = &_keys[i];
      break;
    }
  }

  if (k == nullptr) {
    if (_keyCount == MAX_KEYS) {
      _overflow++;
      return true;
    }
    const uint32_t period = periodFor(msgid);
    _keys[_keyCount++] = Key{sysid, compid, msgid, period, t_us + period};
    return true;  // the first frame of a stream is always kept
  }

  if (k->periodUs == 0) return true;

  const uint64_t tolerance = k->periodUs / 4;
  if (t_us + tolerance < k->nextUs) return false;

  // On the grid: next step. Far after the grid (pause in the stream): start the grid again.
  k->nextUs = (t_us > k->nextUs + k->periodUs) ? t_us + k->periodUs : k->nextUs + k->periodUs;
  return true;
}
