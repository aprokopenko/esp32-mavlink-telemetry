// GET /api/sessions: the session folders with the values of meta.txt.
// GET /api/files?session=S0007: the files of a session.

#include <Arduino.h>
#include <inttypes.h>

#include "app/app_task.h"
#include "app/loop_yield.h"
#include "config.h"
#include "log_paths.h"
#include "zip_stream.h"
#include "web_util.h"

namespace {

constexpr size_t ZIP_NAME_MAX = ZipStreamWriter::NAME_MAX_LEN + 1;

void writeAnchor(ChunkWriter& out, const TimeAnchor& a) {
  if (!a.valid()) {
    out.printf("null");
    return;
  }
  out.printf("{\"source\":\"%s\",\"utc_ms\":%" PRIu64 ",\"t_us\":%" PRIu64 "}", timeSourceName(a.source()), a.utcMs(),
             a.tUs());
}

struct SessionSums {
  uint32_t files;
  uint64_t bytes;
  uint32_t firstPart;
  uint32_t lastPart;
};

bool addToSums(void* ctx, const char*, uint32_t part, fs::File& f) {
  SessionSums* s = static_cast<SessionSums*>(ctx);
  s->files++;
  s->bytes += f.size();
  if (part > 0) {
    if (s->firstPart == 0 || part < s->firstPart) s->firstPart = part;
    if (part > s->lastPart) s->lastPart = part;
  }
  return true;
}

esp_err_t getSessions(httpd_req_t* req) {
  fs::LittleFSFS& logs = *webContext().logs;
  uint32_t current = 0;
  const bool haveCurrent = webCurrentSession(current);

  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  ChunkWriter out(req);
  out.printf("{\"boot\":%" PRIu32 ",\"sessions\":[", deviceState().counters.boot);

  const uint32_t t0 = millis();
  uint32_t total = 0;
  bool first = true;
  fs::File root = logs.open("/");
  bool isDir = false;
  // Names only: a session folder is not opened here, webForEachSessionFile opens it.
  for (String name = root ? root.getNextFileName(&isDir) : String(); name.length() > 0;
       name = root.getNextFileName(&isDir)) {
    uint32_t session = 0;
    if (!isDir || !logParseSessionDir(logBaseName(name.c_str()), session)) continue;
    SessionSums sums{};
    webForEachSessionFile(session, addToSums, &sums);
    total += sums.files;

    SessionMetaSummary meta{};
    const bool haveMeta = webReadSessionMeta(session, meta);
    out.printf("%s{\"name\":\"S%04" PRIu32 "\",\"session\":%" PRIu32 ",\"current\":%s,\"files\":%" PRIu32
               ",\"bytes\":%" PRIu64 ",\"first_part\":%" PRIu32 ",\"last_part\":%" PRIu32 ",\"meta\":%s",
               first ? "" : ",", session, session, haveCurrent && session == current ? "true" : "false", sums.files,
               sums.bytes, sums.firstPart, sums.lastPart, haveMeta ? "true" : "false");
    if (haveMeta) {
      out.printf(",\"boot\":%" PRIu32 ",\"start_t_us\":%" PRIu64 ",\"end_t_us\":%" PRIu64 ",\"anchor\":", meta.boot,
                 meta.startUs, meta.endUs);
      writeAnchor(out, meta.anchor);
    }
    out.write("}", 1);
    first = false;
  }
  if (root) root.close();
  out.printf("]}");
  out.end();
  log_i("web: sessions: %u files, %u ms", unsigned(total), unsigned(millis() - t0));
  return ESP_OK;
}

struct FileListCtx {
  ChunkWriter* out;
  bool first;
  uint32_t count;
};

bool addToList(void* ctx, const char* relName, uint32_t, fs::File& f) {
  FileListCtx* c = static_cast<FileListCtx*>(ctx);
  c->out->printf("%s{\"name\":\"%s\",\"size\":%u}", c->first ? "" : ",", relName, unsigned(f.size()));
  c->first = false;
  c->count++;
  return !c->out->failed();
}

esp_err_t getFiles(httpd_req_t* req) {
  uint32_t session = 0;
  if (!webQuerySession(req, session)) return webSendError(req, "400 Bad Request", "session?");
  char dir[LOG_PATH_MAX];
  logSessionDir(dir, sizeof(dir), session);
  if (!webContext().logs->exists(dir)) return webSendError(req, "404 Not Found", "no such session");

  uint32_t current = 0;
  const bool isCurrent = webCurrentSession(current) && current == session;
  const uint32_t t0 = millis();
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  ChunkWriter out(req);
  out.printf("{\"name\":\"S%04" PRIu32 "\",\"current\":%s,\"files\":[", session, isCurrent ? "true" : "false");
  FileListCtx ctx{&out, true, 0};
  webForEachSessionFile(session, addToList, &ctx);
  out.printf("]}");
  out.end();
  log_i("web: files S%04" PRIu32 ": %u files, %u ms", session, unsigned(ctx.count), unsigned(millis() - t0));
  return ESP_OK;
}

}  // namespace

bool webForEachSessionFile(uint32_t session, SessionFileFn fn, void* ctx) {
  fs::LittleFSFS& logs = *webContext().logs;
  char dir[LOG_PATH_MAX];
  logSessionDir(dir, sizeof(dir), session);
  fs::File d = logs.open(dir);
  if (!d || !d.isDirectory()) return false;

  LoopYield yield(FLASH_LOOP_YIELD_EVERY);
  bool go = true;
  bool isDir = false;
  for (String path = d.getNextFileName(&isDir); go && path.length() > 0; path = d.getNextFileName(&isDir)) {
    yield.step();
    const char* base = logBaseName(path.c_str());
    uint32_t part = 0;
    if (!isDir) {
      fs::File f = logs.open(path, FILE_READ);
      if (f) go = fn(ctx, base, 0, f);
      f.close();
    } else if (logParsePartDir(base, part)) {
      // A part folder has ~20 files: opening each one for its size is cheap.
      fs::File pd = logs.open(path);
      for (fs::File f = pd ? pd.openNextFile() : fs::File(); go && f; f = pd.openNextFile()) {
        yield.step();
        if (!f.isDirectory()) {
          char rel[ZIP_NAME_MAX];
          snprintf(rel, sizeof(rel), "%s/%s", base, f.name());
          go = fn(ctx, rel, part, f);
        }
        f.close();
      }
      if (pd) pd.close();
    }
  }
  d.close();
  return true;
}

bool webReadSessionMeta(uint32_t session, SessionMetaSummary& out) {
  char path[LOG_PATH_MAX];
  logSessionFile(path, sizeof(path), session, LOG_META_FILE);
  fs::File f = webContext().logs->open(path, FILE_READ);
  if (!f) return false;
  char buf[WEB_META_READ_MAX];
  const size_t n = f.read(reinterpret_cast<uint8_t*>(buf), sizeof(buf));
  f.close();
  return sessionMetaParse(buf, n, out);
}

uint64_t webSessionStartUtcMs(const SessionMetaSummary& meta) {
  if (meta.anchor.valid()) return meta.anchor.toUtcMs(meta.startUs);
  const DeviceState st = deviceState();
  if (meta.boot == st.counters.boot && st.timeAnchor.valid()) return st.timeAnchor.toUtcMs(meta.startUs);
  return 0;
}

void apiSessionsRegister(httpd_handle_t server) {
  const httpd_uri_t list = {"/api/sessions", HTTP_GET, getSessions, nullptr};
  const httpd_uri_t fileList = {"/api/files", HTTP_GET, getFiles, nullptr};
  httpd_register_uri_handler(server, &list);
  httpd_register_uri_handler(server, &fileList);
}
