#pragma once
// Decimation of each (sysid, compid, msgid) stream to a max rate. For one reader (the logger): no lock.
//
// The accepted frames follow a time grid with the step 1/max_hz. A frame is accepted when it comes not
// earlier than 1/4 step before the next grid point. So a stream at the limit rate with jitter is not
// cut, and over a long time the accepted rate is not more than max_hz. After a pause the grid starts
// again from the next frame (no burst to "catch up").

#include <stddef.h>
#include <stdint.h>

struct RateRule {
  uint32_t msgid;
  float max_hz;  // 0 = no limit
};

class RateLimiter {
public:
  static constexpr size_t MAX_KEYS = 64;

  // rules must live for the full program run. Messages without a rule use defaultHz (0 = no limit).
  RateLimiter(const RateRule* rules, size_t ruleCount, float defaultHz)
      : _rules(rules), _ruleCount(ruleCount), _defaultHz(defaultHz) {}

  // true: keep the frame. Frames of a new key when all MAX_KEYS are in use are kept (and counted).
  bool accept(uint8_t sysid, uint8_t compid, uint32_t msgid, uint64_t t_us);

  uint32_t overflow() const { return _overflow; }

private:
  struct Key {
    uint8_t sysid;
    uint8_t compid;
    uint32_t msgid;
    uint32_t periodUs;  // 0 = no limit
    uint64_t nextUs;
  };

  uint32_t periodFor(uint32_t msgid) const;

  const RateRule* _rules;
  size_t _ruleCount;
  float _defaultHz;
  Key _keys[MAX_KEYS];
  size_t _keyCount = 0;
  uint32_t _overflow = 0;
};
