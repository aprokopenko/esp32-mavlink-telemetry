// GET /api/status: one JSON object for the status block of the page (polled each 2 s).

#include <Arduino.h>
#include <inttypes.h>

#include "app/app_task.h"
#include "handlers/session_logger.h"
#include "link/fc_link_task.h"
#include "web_util.h"

namespace {

const char* logState(const SessionLoggerStatus& lg) {
  if (lg.paused) return "paused";
  if (lg.active) return "recording";
  return "waiting";  // no link yet
}

// Minutes as JSON: null when the rate is not known.
void writeMinutes(ChunkWriter& out, const char* key, uint64_t bytes, float bytesPerSec) {
  if (bytesPerSec < 1.0f) {
    out.printf("\"%s\":null", key);
  } else {
    out.printf("\"%s\":%.1f", key, double(bytes) / double(bytesPerSec) / 60.0);
  }
}

esp_err_t getStatus(httpd_req_t* req) {
  const DeviceState st = deviceState();
  const FcLinkStatus link = fcLinkStatus();
  const SessionLoggerStatus lg = sessionLoggerStatus();
  fs::LittleFSFS& logs = *webContext().logs;

  const uint64_t used = logs.usedBytes();
  const uint64_t total = lg.ready ? lg.totalBytes : logs.totalBytes();
  const uint64_t quota = total * st.settings.logQuotaPct / 100;

  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  ChunkWriter out(req);
  out.printf("{\"t_us\":%" PRIu64 ",\"boot\":%" PRIu32 ",", uint64_t(esp_timer_get_time()), st.counters.boot);

  out.printf("\"link\":{\"up\":%s,\"sysid\":%u,\"compid\":%u,\"armed\":%s,\"mode\":%" PRIu32
             ",\"fps\":%.1f,\"bps\":%.0f,\"frames\":%" PRIu32 ",\"seq_lost\":%" PRIu32 ",\"crc\":%" PRIu32
             ",\"rx_ovf\":%" PRIu32 ",\"v1\":%" PRIu32 "},",
             st.linkUp ? "true" : "false", st.fcSysid, st.fcCompid, st.armed ? "true" : "false", st.mode,
             double(link.framesPerSec), double(link.bytesPerSec), link.frames, link.seqLost, link.crcErrors,
             link.rxOverflows, link.v1Ignored);

  out.printf("\"log\":{\"state\":\"%s\",\"session\":%" PRIu32 ",\"part\":%" PRIu32 ",\"part_kb\":%" PRIu32
             ",\"part_bytes\":%" PRIu32 ",\"bps\":%.0f,\"lost\":%" PRIu32 ",\"errors\":%" PRIu32 "},",
             logState(lg), lg.session, lg.part, lg.partKb, lg.partBytes, double(lg.bytesPerSec), lg.lostFrames,
             lg.writeErrors);

  out.printf("\"fs\":{\"used\":%" PRIu64 ",\"total\":%" PRIu64 ",\"quota_pct\":%" PRIu32 ",", used, total,
             st.settings.logQuotaPct);
  writeMinutes(out, "minutes_to_rotation", quota > used ? quota - used : 0, lg.bytesPerSec);
  out.write(",", 1);
  writeMinutes(out, "minutes_history", quota, lg.bytesPerSec);
  out.write("},", 2);

  if (st.timeAnchor.valid()) {
    out.printf("\"time_anchor\":{\"source\":\"%s\",\"utc_ms\":%" PRIu64 ",\"t_us\":%" PRIu64 "},",
               timeSourceName(st.timeAnchor.source()), st.timeAnchor.utcMs(), st.timeAnchor.tUs());
  } else {
    out.printf("\"time_anchor\":null,");
  }

  out.printf("\"settings\":{\"part_kb\":%" PRIu32 ",\"quota_pct\":%" PRIu32 ",\"max_hz_default\":%g},",
             lg.partKb, st.settings.logQuotaPct, double(st.settings.logMaxHzDefault));
  out.printf("\"heap_free\":%u,\"psram_free\":%u}", unsigned(ESP.getFreeHeap()), unsigned(ESP.getFreePsram()));
  out.end();
  return ESP_OK;
}

}  // namespace

void apiStatusRegister(httpd_handle_t server) {
  const httpd_uri_t uri = {"/api/status", HTTP_GET, getStatus, nullptr};
  httpd_register_uri_handler(server, &uri);
}
