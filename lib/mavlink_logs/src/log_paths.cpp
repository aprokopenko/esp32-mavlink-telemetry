#include "log_paths.h"

#include <inttypes.h>
#include <stdio.h>

namespace {

// snprintf result -> length, 0 when cut or on error.
size_t result(int n, size_t size) {
  if (n < 0 || static_cast<size_t>(n) >= size) return 0;
  return static_cast<size_t>(n);
}

}  // namespace

size_t logSessionDir(char* buf, size_t size, uint32_t session) {
  return result(snprintf(buf, size, "/S%04" PRIu32, session), size);
}

size_t logSessionFile(char* buf, size_t size, uint32_t session, const char* file) {
  return result(snprintf(buf, size, "/S%04" PRIu32 "/%s", session, file), size);
}

size_t logPartFile(char* buf, size_t size, uint32_t session, const char* msgName, uint32_t part) {
  return result(snprintf(buf, size, "/S%04" PRIu32 "/%s.%03" PRIu32 ".csv", session, msgName, part), size);
}
