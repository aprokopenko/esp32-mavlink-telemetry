#include "session_meta.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

namespace {

// [begin, end) without spaces at both ends.
void trim(const char*& begin, const char*& end) {
  while (begin < end && (*begin == ' ' || *begin == '\t')) ++begin;
  while (end > begin && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) --end;
}

bool equals(const char* begin, const char* end, const char* word) {
  const size_t n = strlen(word);
  return static_cast<size_t>(end - begin) == n && strncmp(begin, word, n) == 0;
}

uint64_t toNumber(const char* begin, const char* end) {
  char buf[24];
  const size_t n = static_cast<size_t>(end - begin) < sizeof(buf) - 1 ? static_cast<size_t>(end - begin) : sizeof(buf) - 1;
  memcpy(buf, begin, n);
  buf[n] = '\0';
  return strtoull(buf, nullptr, 10);
}

}  // namespace

bool sessionMetaParse(const char* text, size_t len, SessionMetaSummary& out) {
  out = SessionMetaSummary{};
  enum class Section { OTHER, SESSION, TIME_ANCHOR } section = Section::OTHER;
  bool haveNumber = false;
  TimeSource anchorSource = TimeSource::NONE;
  uint64_t anchorUtc = 0;
  uint64_t anchorUs = 0;

  const char* p = text;
  const char* textEnd = text + len;
  while (p < textEnd) {
    const char* lineEnd = static_cast<const char*>(memchr(p, '\n', static_cast<size_t>(textEnd - p)));
    if (lineEnd == nullptr) lineEnd = textEnd;
    const char* b = p;
    const char* e = lineEnd;
    p = lineEnd + 1;
    trim(b, e);
    if (b == e) continue;

    if (*b == '[') {
      if (equals(b, e, "[session]")) {
        section = Section::SESSION;
      } else if (equals(b, e, "[time_anchor]")) {
        section = Section::TIME_ANCHOR;
      } else {
        section = Section::OTHER;
      }
      continue;
    }
    const char* eq = static_cast<const char*>(memchr(b, '=', static_cast<size_t>(e - b)));
    if (eq == nullptr || section == Section::OTHER) continue;
    const char* kb = b;
    const char* ke = eq;
    const char* vb = eq + 1;
    const char* ve = e;
    trim(kb, ke);
    trim(vb, ve);

    if (section == Section::SESSION) {
      if (equals(kb, ke, "number")) {
        out.session = static_cast<uint32_t>(toNumber(vb, ve));
        haveNumber = true;
      } else if (equals(kb, ke, "boot")) {
        out.boot = static_cast<uint32_t>(toNumber(vb, ve));
      } else if (equals(kb, ke, "start_t_us")) {
        out.startUs = toNumber(vb, ve);
      } else if (equals(kb, ke, "end_t_us")) {
        out.endUs = toNumber(vb, ve);
      }
    } else {
      if (equals(kb, ke, "source")) {
        if (equals(vb, ve, timeSourceName(TimeSource::FC))) anchorSource = TimeSource::FC;
        if (equals(vb, ve, timeSourceName(TimeSource::BROWSER))) anchorSource = TimeSource::BROWSER;
      } else if (equals(kb, ke, "utc_ms")) {
        anchorUtc = toNumber(vb, ve);
      } else if (equals(kb, ke, "t_us")) {
        anchorUs = toNumber(vb, ve);
      }
    }
  }
  if (anchorSource != TimeSource::NONE) out.anchor.offer(anchorSource, anchorUtc, anchorUs);
  return haveNumber;
}
