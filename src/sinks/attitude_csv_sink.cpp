#include "attitude_csv_sink.h"

#include <inttypes.h>

#include "config.h"

void AttitudeCsvSink::poll(uint32_t now_ms) {
  Frame fr;
  while (_ctx.frames->next(fr, 0)) {
    if (fr.msg.msgid != MAVLINK_MSG_ID_ATTITUDE) continue;

    if (BUF_SIZE - _len < CSV_LINE_MAX) flush();

    mavlink_attitude_t att;
    mavlink_msg_attitude_decode(&fr.msg, &att);
    const int n = snprintf(_buf + _len, BUF_SIZE - _len, "%" PRIu64 ",%" PRIu32 ",%.7g,%.7g,%.7g,%.7g,%.7g,%.7g\n",
                           fr.t_us, att.time_boot_ms, att.roll, att.pitch, att.yaw, att.rollspeed,
                           att.pitchspeed, att.yawspeed);
    if (n > 0 && size_t(n) < BUF_SIZE - _len) _len += size_t(n);
  }

  if (now_ms - _lastFlushMs >= LOG_FLUSH_PERIOD_MS) {
    flush();
    _lastFlushMs = now_ms;
  }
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
  if (f.size() == 0) f.print("t_us,time_boot_ms,roll,pitch,yaw,rollspeed,pitchspeed,yawspeed\n");

  const size_t written = f.write(reinterpret_cast<const uint8_t*>(_buf), _len);
  if (written != _len) log_e("write %s: %u of %u bytes", PATH, unsigned(written), unsigned(_len));
  f.close();
  _len = 0;
}
