#pragma once
// Settings in NVS (namespace "settings"). A key that is not in NVS, or has a value out of range,
// gets the default from config.h. No API to change them yet (later: web page).
// Also the start counters (namespace "counters"): boot and session.

#include <stdint.h>

struct Settings {
  uint32_t logPartKb;    // log.part_kb: size of one log part, all files of the part together
  uint32_t logQuotaPct;  // log.quota_pct: rotation starts above this use of the log partition
  float logMaxHzDefault;  // log.max_hz_default: max log rate of messages not in the rate table (0 = no limit)
};

// Reads the settings and prints each value to Serial ("nvs" or "default").
// Returns the defaults when NVS cannot be opened.
// Call before the tasks start (or from one task only).
Settings settingsLoad();

struct StartCounters {
  uint32_t boot;     // +1 on each start
  uint32_t session;  // +1 on each start and on each "delete all logs" (stage 5)
};

// +1 to both counters, writes them to NVS and returns the new values (the first start gives 1 and 1).
// Returns false when NVS cannot be opened or written (out holds the values, they are not saved).
bool startCountersNext(StartCounters& out);

// +1 to the session counter only ("delete all logs"). Returns the new session, 0 on an NVS error.
uint32_t sessionCounterNext();
