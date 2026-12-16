#include "session_meta.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>

#include "msg_meta.h"

namespace {

// One line at a time through a small buffer: the full text can be long (many parts).
class LineWriter {
public:
  LineWriter(MetaWriteFn write, void* ctx) : _write(write), _ctx(ctx) {}

  bool line(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    if (!_ok) return false;
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(_buf, sizeof(_buf), fmt, args);
    va_end(args);
    // A line never is longer than the buffer (names <= ~50 chars), but do not write a cut line.
    if (n < 0 || static_cast<size_t>(n) >= sizeof(_buf)) {
      _ok = false;
      return false;
    }
    _ok = _write(_ctx, _buf, static_cast<size_t>(n));
    return _ok;
  }

  bool ok() const { return _ok; }

private:
  MetaWriteFn _write;
  void* _ctx;
  bool _ok = true;
  char _buf[128];
};

}  // namespace

bool sessionMetaWrite(const SessionMeta& m, MetaWriteFn write, void* ctx) {
  LineWriter w(write, ctx);

  w.line("[session]\n");
  w.line("number = %" PRIu32 "\n", m.session);
  w.line("boot = %" PRIu32 "\n", m.boot);
  w.line("build = %s\n", m.build != nullptr ? m.build : "");
  w.line("start_t_us = %" PRIu64 "\n", m.startUs);
  w.line("end_t_us = %" PRIu64 "\n", m.endUs);

  if (m.anchor.valid()) {
    w.line("\n[time_anchor]\n");
    w.line("source = %s\n", timeSourceName(m.anchor.source()));
    w.line("utc_ms = %" PRIu64 "\n", m.anchor.utcMs());
    w.line("t_us = %" PRIu64 "\n", m.anchor.tUs());
  }

  w.line("\n[settings]\n");
  w.line("part_kb = %" PRIu32 "\n", m.partKb);
  w.line("quota_pct = %" PRIu32 "\n", m.quotaPct);
  w.line("max_hz_default = %g\n", double(m.maxHzDefault));

  w.line("\n[rates]\n");
  if (m.rates != nullptr) {
    for (size_t i = 0; i < m.rates->count(); ++i) {
      const StreamRate r = m.rates->at(i);
      const mavlink_message_info_t* info = msgMetaFind(r.msgid);
      if (info != nullptr) {
        w.line("%s = %g\n", info->name, double(r.hz));
      } else {
        w.line("msgid_%" PRIu32 " = %g\n", r.msgid, double(r.hz));
      }
    }
  }

  w.line("\n[parts]\n");
  for (size_t i = 0; i < m.partCount; ++i) {
    w.line("%u = %" PRIu64 "\n", unsigned(i + 1), m.partStartUs[i]);
  }

  return w.ok();
}
