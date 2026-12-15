#include "attitude_csv_sink.h"

void AttitudeCsvSink::poll(uint32_t now_ms) {
  Frame fr;
  fs::File f;

  const char *path = "/proto/ATTITUDE.csv";
  if (!_ctx.logs->exists(path)) {
    f = _ctx.logs->open(path, FILE_WRITE, true);
    f.print("t_us,time_boot_ms,roll,pitch,yaw,rollspeed,pitchspeed,yawspeed\n");
  } else {
    f = _ctx.logs->open(path, FILE_APPEND, true);
  }

  if (!f) { log_e("unable to open file."); return; }

  while (_ctx.frames->next(fr, 0)) {
    _ctx.frames->next(fr, portMAX_DELAY);

    // ignore other messages
    if (fr.msg.msgid != MAVLINK_MSG_ID_ATTITUDE) {
      return;
    }

    mavlink_attitude_t att;
    mavlink_msg_attitude_decode(&fr.msg, &att);

    char line[256];
    snprintf(line, sizeof(line), "%llu,%lu,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g", fr.t_us, att.time_boot_ms, att.roll, att.pitch, att.yaw, att.rollspeed, att.pitchspeed, att.yawspeed);


    f.printf("%s\n", line);
  }

  f.close();
}
