#pragma once
// Names of the log files. Paths start at the root of the log partition.
//
//   /S0007/                       session folder (4 digits, more when the number is larger)
//   /S0007/meta.txt               session metadata (INI)
//   /S0007/events.csv             events
//   /S0007/ATTITUDE.001.csv       message file of part 1 (3 digits, more when the number is larger)
//
// All functions write a '\0'-terminated string and return its length, or 0 when buf is too small.

#include <stddef.h>
#include <stdint.h>

// Longest path: "/S" + 10 digits + "/" + message name (max ~40) + "." + 5 digits + ".csv". 64 is enough.
constexpr size_t LOG_PATH_MAX = 64;

constexpr const char* LOG_META_FILE = "meta.txt";
constexpr const char* LOG_META_TMP_FILE = "meta.tmp";
constexpr const char* LOG_EVENTS_FILE = "events.csv";

// "/S0007"
size_t logSessionDir(char* buf, size_t size, uint32_t session);
// "/S0007/meta.txt" (file = LOG_META_FILE etc.)
size_t logSessionFile(char* buf, size_t size, uint32_t session, const char* file);
// "/S0007/ATTITUDE.001.csv"
size_t logPartFile(char* buf, size_t size, uint32_t session, const char* msgName, uint32_t part);
