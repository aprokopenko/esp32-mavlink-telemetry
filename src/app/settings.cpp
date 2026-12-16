#include "settings.h"

#include <Arduino.h>
#include <Preferences.h>
#include <inttypes.h>

#include "config.h"

namespace {

// NVS namespaces and keys: not more than 15 characters each.
constexpr const char* SETTINGS_NAMESPACE = "settings";
constexpr const char* KEY_LOG_PART_KB = "log_part_kb";
constexpr const char* KEY_LOG_QUOTA_PCT = "log_quota_pct";
constexpr const char* KEY_LOG_MAX_HZ_DEFAULT = "log_max_hz_def";

constexpr const char* COUNTERS_NAMESPACE = "counters";
constexpr const char* KEY_BOOT = "boot";
constexpr const char* KEY_SESSION = "session";

// Valid ranges. A value out of range in NVS is not used.
constexpr uint32_t LOG_PART_KB_MIN = 64;
constexpr uint32_t LOG_PART_KB_MAX = 4096;
constexpr uint32_t LOG_QUOTA_PCT_MIN = 50;
constexpr uint32_t LOG_QUOTA_PCT_MAX = 95;
constexpr float LOG_MAX_HZ_MAX = 50.0f;

const char* sourceName(bool fromNvs) { return fromNvs ? "nvs" : "default"; }

uint32_t readUInt(Preferences& prefs, const char* key, uint32_t def, uint32_t min, uint32_t max) {
  if (!prefs.isKey(key)) {
    log_i("setting %s = %" PRIu32 " (%s)", key, def, sourceName(false));
    return def;
  }
  const uint32_t v = prefs.getUInt(key, def);
  if (v < min || v > max) {
    log_w("setting %s = %" PRIu32 " in NVS is out of range %" PRIu32 "..%" PRIu32 ": use default %" PRIu32, key, v,
          min, max, def);
    return def;
  }
  log_i("setting %s = %" PRIu32 " (%s)", key, v, sourceName(true));
  return v;
}

float readFloat(Preferences& prefs, const char* key, float def, float min, float max) {
  if (!prefs.isKey(key)) {
    log_i("setting %s = %.2f (%s)", key, double(def), sourceName(false));
    return def;
  }
  const float v = prefs.getFloat(key, def);
  if (!(v >= min && v <= max)) {  // also false for NaN
    log_w("setting %s = %.2f in NVS is out of range %.2f..%.2f: use default %.2f", key, double(v), double(min),
          double(max), double(def));
    return def;
  }
  log_i("setting %s = %.2f (%s)", key, double(v), sourceName(true));
  return v;
}

}  // namespace

Settings settingsLoad() {
  Settings s{LOG_PART_KB_DEFAULT, LOG_QUOTA_PCT_DEFAULT, LOG_MAX_HZ_DEFAULT};

  Preferences prefs;
  // Not read-only: a read-only begin() of a namespace that is not there yet prints an IDF error each start.
  // Nothing is written here.
  if (!prefs.begin(SETTINGS_NAMESPACE, false)) {
    log_e("settings: cannot open NVS, defaults: log_part_kb %" PRIu32 ", log_quota_pct %" PRIu32
          ", log_max_hz_def %.2f",
          s.logPartKb, s.logQuotaPct, double(s.logMaxHzDefault));
    return s;
  }
  s.logPartKb = readUInt(prefs, KEY_LOG_PART_KB, s.logPartKb, LOG_PART_KB_MIN, LOG_PART_KB_MAX);
  s.logQuotaPct = readUInt(prefs, KEY_LOG_QUOTA_PCT, s.logQuotaPct, LOG_QUOTA_PCT_MIN, LOG_QUOTA_PCT_MAX);
  s.logMaxHzDefault = readFloat(prefs, KEY_LOG_MAX_HZ_DEFAULT, s.logMaxHzDefault, 0.0f, LOG_MAX_HZ_MAX);
  prefs.end();
  return s;
}

bool startCountersNext(StartCounters& out) {
  out = {0, 0};
  Preferences prefs;
  if (!prefs.begin(COUNTERS_NAMESPACE, false)) return false;
  out.boot = prefs.getUInt(KEY_BOOT, 0) + 1;
  out.session = prefs.getUInt(KEY_SESSION, 0) + 1;
  const bool ok = prefs.putUInt(KEY_BOOT, out.boot) == sizeof(uint32_t) &&
                  prefs.putUInt(KEY_SESSION, out.session) == sizeof(uint32_t);
  prefs.end();
  return ok;
}

uint32_t sessionCounterNext() {
  Preferences prefs;
  if (!prefs.begin(COUNTERS_NAMESPACE, false)) return 0;
  const uint32_t session = prefs.getUInt(KEY_SESSION, 0) + 1;
  const bool ok = prefs.putUInt(KEY_SESSION, session) == sizeof(uint32_t);
  prefs.end();
  return ok ? session : 0;
}
