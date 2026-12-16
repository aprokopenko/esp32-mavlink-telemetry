#pragma once
// Names of the log files. Paths start at the root of the log partition.
//
//   /S0007/                       session folder (4 digits, more when the number is larger)
//   /S0007/meta.txt               session metadata (INI)
//   /S0007/001/                   part 1 (3 digits, more when the number is larger)
//   /S0007/001/ATTITUDE.csv       message file of part 1
//
// A folder for each part: LittleFS finds a name by a walk through its folder, so small folders keep
// the lists, the ZIP and the rotation fast. To delete a part = to delete its folder.
//
// The make functions write a '\0'-terminated string and return its length, or 0 when buf is too small.
// The parse functions take a name without the folder (as a folder listing gives it).

#include <stddef.h>
#include <stdint.h>

// Longest path: "/S" + 10 digits + "/" + 5 digits + "/" + message name (max ~40) + ".csv". 64 is enough.
constexpr size_t LOG_PATH_MAX = 64;

constexpr const char* LOG_META_FILE = "meta.txt";
constexpr const char* LOG_META_TMP_FILE = "meta.tmp";

// "/S0007"
size_t logSessionDir(char* buf, size_t size, uint32_t session);
// "/S0007/meta.txt" (file = LOG_META_FILE etc.)
size_t logSessionFile(char* buf, size_t size, uint32_t session, const char* file);
// "/S0007/001"
size_t logPartDir(char* buf, size_t size, uint32_t session, uint32_t part);
// "/S0007/001/ATTITUDE.csv"
size_t logPartFile(char* buf, size_t size, uint32_t session, const char* msgName, uint32_t part);

// "S0007" -> 7. false: not a session folder name ("S" and only digits).
bool logParseSessionDir(const char* name, uint32_t& session);

// "001" -> 1. false: not a part folder name (only digits).
bool logParsePartDir(const char* name, uint32_t& part);

// The last name of a path: "/S0007/001" -> "001". The path itself when it has no '/'.
const char* logBaseName(const char* path);
