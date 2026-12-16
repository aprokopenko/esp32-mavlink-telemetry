#pragma once
// meta.txt of a session: INI text. The logger writes the full file again on each change
// (meta.tmp, then rename), so the file is always complete. Python reads it with configparser
// (note: configparser makes the keys lowercase), the firmware with sessionMetaParse().
//
//   [session]
//   number = 7
//   boot = 12
//   build = Dec 16 2026 12:00:00
//   start_t_us = 1234567
//   end_t_us = 181234567
//
//   [time_anchor]          only when the anchor is valid
//   source = fc
//   utc_ms = 1798000000000
//   t_us = 2345678
//
//   [settings]
//   part_kb = 1024
//   quota_pct = 90
//   max_hz_default = 5
//
//   [rates]                rate table: message name = max Hz
//   ATTITUDE = 10
//
//   [parts]                part number = t_us of its start
//   1 = 1234567
//
// No comments in the file: configparser does not take comments at the end of a line.

#include <stddef.h>
#include <stdint.h>

#include "stream_rate_source.h"
#include "time_anchor.h"

struct SessionMeta {
  uint32_t session;
  uint32_t boot;
  const char* build;  // firmware build date and time
  uint64_t startUs;   // t_us of the session start
  uint64_t endUs;     // t_us of the last update

  TimeAnchor anchor;

  uint32_t partKb;
  uint32_t quotaPct;
  float maxHzDefault;
  const StreamRateSource* rates;  // nullptr: empty [rates]

  // Start t_us of parts 1..partCount (index 0 = part 1).
  const uint64_t* partStartUs;
  size_t partCount;
};

// Gets the text in pieces (for example a file write). Returns false on an error: the writer stops.
using MetaWriteFn = bool (*)(void* ctx, const char* data, size_t len);

// Writes the INI text. Returns false when write() returned false.
bool sessionMetaWrite(const SessionMeta& meta, MetaWriteFn write, void* ctx);

// The values of meta.txt that the session list needs.
struct SessionMetaSummary {
  uint32_t session;
  uint32_t boot;
  uint64_t startUs;
  uint64_t endUs;
  TimeAnchor anchor;  // not valid when meta.txt has no [time_anchor]
};

// Reads the INI text (not '\0'-terminated). Unknown sections and keys are skipped.
// Returns false when [session] number is not there (not a meta.txt).
bool sessionMetaParse(const char* text, size_t len, SessionMetaSummary& out);
