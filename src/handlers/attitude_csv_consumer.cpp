#include "attitude_csv_consumer.h"

#include <inttypes.h>

#include "config.h"
#include "msg_meta.h"

bool AttitudeCsvConsumer::onBegin() {
  // The columns changed in stage 2b (sys, comp): do not mix old and new rows in one file.
  if (_ctx.logs->exists(PATH)) _ctx.logs->remove(PATH);
  _limiter = RateLimiter(_ctx.rates, LOG_MAX_HZ_DEFAULT);
  return true;
}

void AttitudeCsvConsumer::onFrame(const Frame& fr) {
  const mavlink_message_info_t* info = msgMetaFind(fr.msg.msgid);
  if (info == nullptr) return;  // MavParser gives only known msgids

  printFirst(fr, *info);
  countKept(fr);

  if (fr.msg.msgid != MAVLINK_MSG_ID_ATTITUDE) return;

  if (!_headerDone) {
    _len += csvHeader(*info, _buf + _len, BUF_SIZE - _len);
    _headerDone = true;
  }
  if (BUF_SIZE - _len <= csvRowMaxLen(*info)) flush();
  const size_t n = csvRow(fr, *info, _buf + _len, BUF_SIZE - _len);
  if (n == 0) log_e("csv row: no space");
  _len += n;
}

void AttitudeCsvConsumer::onPoll(uint32_t now_ms) {
  if (now_ms - _lastFlushMs >= LOG_FLUSH_PERIOD_MS) {
    flush();
    _lastFlushMs = now_ms;
  }
  if (now_ms - _lastStatusMs >= PROTO_STATUS_PERIOD_MS) {
    printStatus(now_ms);
    _lastStatusMs = now_ms;
  }
}

void AttitudeCsvConsumer::countKept(const Frame& fr) {
  const uint8_t sysid = static_cast<uint8_t>(fr.msg.sysid);
  if (!_limiter.accept(sysid, fr.msg.compid, fr.msg.msgid, fr.t_us)) return;

  for (size_t i = 0; i < _keptCount; ++i) {
    Kept& k = _kept[i];
    if (k.msgid == fr.msg.msgid && k.sysid == sysid && k.compid == fr.msg.compid) {
      k.count++;
      return;
    }
  }
  if (_keptCount < RateLimiter::MAX_KEYS) _kept[_keptCount++] = Kept{sysid, fr.msg.compid, fr.msg.msgid, 1, 0};
}

void AttitudeCsvConsumer::printStatus(uint32_t now_ms) {
  const float periodS = float(now_ms - _lastStatusMs) / 1000.0f;
  const size_t n = _ctx.store->stats(_stats, TELEMETRY_STORE_CAPACITY);

  Serial.printf("--- %.1f s: %u keys, store overflow %" PRIu32 ", limiter overflow %" PRIu32 ", %s lost %llu\n",
                double(now_ms) / 1000.0, unsigned(n), _ctx.store->overflow(), _limiter.overflow(), name(),
                (unsigned long long)lost());
  Serial.printf("%-8s %6s %-24s %8s %7s %8s\n", "sys/comp", "msgid", "name", "count", "Hz", "log Hz");
  for (size_t i = 0; i < n; ++i) {
    const MsgStats& s = _stats[i];
    const mavlink_message_info_t* info = msgMetaFind(s.msgid);

    float keptHz = 0.0f;
    for (size_t k = 0; k < _keptCount; ++k) {
      Kept& kp = _kept[k];
      if (kp.msgid == s.msgid && kp.sysid == s.sysid && kp.compid == s.compid) {
        keptHz = float(kp.count - kp.prevCount) / periodS;
        kp.prevCount = kp.count;
        break;
      }
    }

    char key[12];
    snprintf(key, sizeof(key), "%u/%u", unsigned(s.sysid), unsigned(s.compid));
    Serial.printf("%-8s %6" PRIu32 " %-24s %8" PRIu32 " %7.1f %8.1f\n", key, s.msgid,
                  info != nullptr ? info->name : "?", s.count, double(s.hz), double(keptHz));
  }
}

void AttitudeCsvConsumer::printFirst(const Frame& fr, const mavlink_message_info_t& info) {
  for (size_t i = 0; i < _seenCount; ++i) {
    if (_seen[i] == fr.msg.msgid) return;
  }
  if (_seenCount == SEEN_MAX) return;
  _seen[_seenCount++] = fr.msg.msgid;

  Serial.printf("--- new msg #%u: %s (%" PRIu32 "), max row %u B\n", unsigned(_seenCount), info.name,
                uint32_t(fr.msg.msgid), unsigned(csvRowMaxLen(info)));
  if (csvHeader(info, _line, sizeof(_line)) > 0) Serial.print(_line);
  if (csvRow(fr, info, _line, sizeof(_line)) > 0) Serial.print(_line);
}

void AttitudeCsvConsumer::flush() {
  if (_len == 0) return;

  // create = true: makes the /proto directory when it is not there.
  fs::File f = _ctx.logs->open(PATH, FILE_APPEND, true);
  if (!f) {
    log_e("cannot open %s: %u bytes lost", PATH, unsigned(_len));
    _len = 0;
    return;
  }
  const size_t written = f.write(reinterpret_cast<const uint8_t*>(_buf), _len);
  if (written != _len) log_e("write %s: %u of %u bytes", PATH, unsigned(written), unsigned(_len));
  f.close();
  _len = 0;
}
