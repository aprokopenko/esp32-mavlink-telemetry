#pragma once
// Rate table of the FC streams. One rate for each message: the ESP requests this rate from the FC
// (SET_MESSAGE_INTERVAL) and the log keeps not more than this rate (RateLimiter).
//
// StreamRateSource gives the table. Now: ConstStreamRates (a const table in include/stream_rate_table.h).
// Later: a table from NVS or from the web page.

#include <stddef.h>
#include <stdint.h>

struct StreamRate {
  uint32_t msgid;
  float hz;  // > 0
};

class StreamRateSource {
public:
  virtual ~StreamRateSource() = default;
  virtual size_t count() const = 0;
  // i < count().
  virtual StreamRate at(size_t i) const = 0;
};

// Finds the rate of msgid. Returns false when msgid is not in the table.
bool findStreamRate(const StreamRateSource& rates, uint32_t msgid, float& hz);

// Messages with the same rate. The table is written as groups: one rate for each group.
struct StreamRateGroup {
  float hz;
  const uint32_t* msgids;
  size_t count;
};

// A const table of groups. The groups must live for the full program run.
class ConstStreamRates : public StreamRateSource {
public:
  ConstStreamRates(const StreamRateGroup* groups, size_t groupCount);

  size_t count() const override { return _count; }
  StreamRate at(size_t i) const override;

private:
  const StreamRateGroup* _groups;
  size_t _groupCount;
  size_t _count;
};
