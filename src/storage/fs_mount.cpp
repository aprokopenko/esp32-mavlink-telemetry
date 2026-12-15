#include "fs_mount.h"

#include <Arduino.h>

#include "config.h"

fs::LittleFSFS logFS;
fs::LittleFSFS wwwFS;

namespace {
bool s_logsOk = false;
bool s_wwwOk = false;

void printOne(const char* name, bool ok, fs::LittleFSFS& fs) {
  if (!ok) {
    Serial.printf("fs %-4s: not mounted\n", name);
    return;
  }
  Serial.printf("fs %-4s: %u KB used of %u KB\n", name, unsigned(fs.usedBytes() / 1024),
                unsigned(fs.totalBytes() / 1024));
}
}  // namespace

bool fsMountAll() {
  s_logsOk = logFS.begin(true, LOGS_BASE_PATH, LOGS_MAX_OPEN_FILES, LOGS_PARTITION);
  if (!s_logsOk) log_e("cannot mount partition '%s'", LOGS_PARTITION);

  s_wwwOk = wwwFS.begin(false, WWW_BASE_PATH, WWW_MAX_OPEN_FILES, WWW_PARTITION);
  if (!s_wwwOk) log_w("cannot mount partition '%s': run 'pio run -t uploadfs'", WWW_PARTITION);

  return s_logsOk;  // the logger needs only "logs"
}

void fsPrintInfo() {
  printOne(LOGS_PARTITION, s_logsOk, logFS);
  printOne(WWW_PARTITION, s_wwwOk, wwwFS);
  if (s_wwwOk) {
    File f = wwwFS.open("/index.html");
    Serial.printf("fs www : index.html %s\n", f ? "found" : "NOT found");
  }
}
