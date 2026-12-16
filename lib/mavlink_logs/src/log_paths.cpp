#include "log_paths.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

namespace {

// snprintf result -> length, 0 when cut or on error.
size_t result(int n, size_t size) {
  if (n < 0 || static_cast<size_t>(n) >= size) return 0;
  return static_cast<size_t>(n);
}

// Digits [begin, end) -> value. false: empty, not a digit, or more than uint32_t.
bool parseNumber(const char* begin, const char* end, uint32_t& value) {
  if (begin == end) return false;
  uint64_t v = 0;
  for (const char* p = begin; p != end; ++p) {
    if (*p < '0' || *p > '9') return false;
    v = v * 10 + static_cast<uint64_t>(*p - '0');
    if (v > UINT32_MAX) return false;
  }
  value = static_cast<uint32_t>(v);
  return true;
}

}  // namespace

size_t logSessionDir(char* buf, size_t size, uint32_t session) {
  return result(snprintf(buf, size, "/S%04" PRIu32, session), size);
}

size_t logSessionFile(char* buf, size_t size, uint32_t session, const char* file) {
  return result(snprintf(buf, size, "/S%04" PRIu32 "/%s", session, file), size);
}

size_t logPartDir(char* buf, size_t size, uint32_t session, uint32_t part) {
  return result(snprintf(buf, size, "/S%04" PRIu32 "/%03" PRIu32, session, part), size);
}

size_t logPartFile(char* buf, size_t size, uint32_t session, const char* msgName, uint32_t part) {
  return result(snprintf(buf, size, "/S%04" PRIu32 "/%03" PRIu32 "/%s.csv", session, part, msgName), size);
}

bool logParseSessionDir(const char* name, uint32_t& session) {
  if (name == nullptr || name[0] != 'S') return false;
  return parseNumber(name + 1, name + strlen(name), session);
}

bool logParsePartDir(const char* name, uint32_t& part) {
  if (name == nullptr) return false;
  return parseNumber(name, name + strlen(name), part);
}

const char* logBaseName(const char* path) {
  const char* slash = strrchr(path, '/');
  return slash != nullptr ? slash + 1 : path;
}
