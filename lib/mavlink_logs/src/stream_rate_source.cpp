#include "stream_rate_source.h"

bool findStreamRate(const StreamRateSource& rates, uint32_t msgid, float& hz) {
  const size_t n = rates.count();
  for (size_t i = 0; i < n; ++i) {
    const StreamRate r = rates.at(i);
    if (r.msgid == msgid) {
      hz = r.hz;
      return true;
    }
  }
  return false;
}

ConstStreamRates::ConstStreamRates(const StreamRateGroup* groups, size_t groupCount)
    : _groups(groups), _groupCount(groupCount), _count(0) {
  for (size_t g = 0; g < groupCount; ++g) _count += groups[g].count;
}

StreamRate ConstStreamRates::at(size_t i) const {
  // The table is small (~20 messages): a scan of the groups is fast enough.
  for (size_t g = 0; g < _groupCount; ++g) {
    if (i < _groups[g].count) return StreamRate{_groups[g].msgids[i], _groups[g].hz};
    i -= _groups[g].count;
  }
  return StreamRate{0, 0.0f};  // i >= count(): caller error
}
