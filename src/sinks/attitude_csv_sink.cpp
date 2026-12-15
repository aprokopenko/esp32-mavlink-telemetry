#include "attitude_csv_sink.h"

#include <inttypes.h>

#include "config.h"
#include "msg_meta.h"

bool AttitudeCsvSink::begin(SinkContext& ctx) {
  BaseCsvSink::begin(ctx);
  // The columns changed in stage 2b (sys, comp): do not mix old and new rows in one file.
  if (_ctx.logs->exists(PATH)) _ctx.logs->remove(PATH);
  return true;
}

void AttitudeCsvSink::poll(uint32_t now_ms) {
  Frame fr;
  while (_ctx.frames->next(fr, 0)) {
    const mavlink_message_info_t* info = msgMetaFind(fr.msg.msgid);
    if (info == nullptr) continue;  // MavParser gives only known msgids

    printFirst(fr, *info);

    if (fr.msg.msgid != MAVLINK_MSG_ID_ATTITUDE) continue;

    if (!_headerDone) {
      _len += csvHeader(*info, _buf + _len, BUF_SIZE - _len);
      _headerDone = true;
    }
    if (BUF_SIZE - _len <= csvRowMaxLen(*info)) flush();
    const size_t n = csvRow(fr, *info, _buf + _len, BUF_SIZE - _len);
    if (n == 0) log_e("csv row: no space");
    _len += n;
  }

  if (now_ms - _lastFlushMs >= LOG_FLUSH_PERIOD_MS) {
    flush();
    _lastFlushMs = now_ms;
  }
}

void AttitudeCsvSink::printFirst(const Frame& fr, const mavlink_message_info_t& info) {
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

void AttitudeCsvSink::flush() {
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
