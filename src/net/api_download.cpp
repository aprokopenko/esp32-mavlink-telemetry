// GET /api/file?session=S0007&name=001/ATTITUDE.csv: one file (name as /api/files gives it).
// GET /api/zip?session=S0007 | ?all=1: ZIP (store, streamed). "all" is without the current session.
// The current session cannot be downloaded (its files change).

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <inttypes.h>
#include <string.h>

#include "config.h"
#include "log_paths.h"
#include "web_util.h"
#include "zip_stream.h"

namespace {

// A file of a session: "meta.txt" or "001/ATTITUDE.csv". Not empty, no "..", not more than one '/'.
bool validFileName(const char* name) {
  if (name[0] == '\0' || name[0] == '/' || strstr(name, "..") != nullptr) return false;
  const char* slash = strchr(name, '/');
  return slash == nullptr || strchr(slash + 1, '/') == nullptr;
}

bool isCurrent(uint32_t session) {
  uint32_t current = 0;
  return webCurrentSession(current) && current == session;
}

esp_err_t getFile(httpd_req_t* req) {
  uint32_t session = 0;
  char name[64];
  if (!webQuerySession(req, session) || !webQueryValue(req, "name", name, sizeof(name)) || !validFileName(name)) {
    return webSendError(req, "400 Bad Request", "session? name?");
  }
  if (isCurrent(session)) return webSendError(req, "409 Conflict", "current session: pause the log first");

  char path[LOG_PATH_MAX];
  if (logSessionFile(path, sizeof(path), session, name) == 0) return webSendError(req, "400 Bad Request", "name");
  fs::File f = webContext().logs->open(path, FILE_READ);
  if (!f || f.isDirectory()) return webSendError(req, "404 Not Found", "no such file");

  char disposition[96];
  snprintf(disposition, sizeof(disposition), "attachment; filename=\"S%04" PRIu32 "_%s\"", session, name);
  for (char* c = disposition; *c != '\0'; ++c) {
    if (*c == '/') *c = '_';  // "S0007_001_ATTITUDE.csv"
  }
  httpd_resp_set_type(req, strstr(name, ".csv") != nullptr ? "text/csv" : "text/plain");
  httpd_resp_set_hdr(req, "Content-Disposition", disposition);

  ChunkWriter out(req);
  uint8_t buf[1024];
  size_t n;
  while ((n = f.read(buf, sizeof(buf))) > 0) {
    if (!out.write(buf, n)) break;
  }
  f.close();
  out.end();
  return ESP_OK;
}

bool zipWrite(void* ctx, const uint8_t* data, size_t len) { return static_cast<ChunkWriter*>(ctx)->write(data, len); }

struct ZipCtx {
  ZipStreamWriter* zip;
  uint32_t session;
  uint64_t utcMs;
  uint8_t* buf;
  size_t bufSize;
};

bool addToZip(void* ctx, const char* relName, uint32_t, fs::File& f) {
  ZipCtx* c = static_cast<ZipCtx*>(ctx);
  char name[ZipStreamWriter::NAME_MAX_LEN + 1];
  snprintf(name, sizeof(name), "S%04" PRIu32 "/%s", c->session, relName);
  bool ok = c->zip->beginFile(name, c->utcMs);
  size_t n;
  while (ok && (n = f.read(c->buf, c->bufSize)) > 0) ok = c->zip->writeData(c->buf, n);
  return ok && c->zip->endFile();
}

// Adds all files of one session as "S0007/meta.txt", "S0007/001/ATTITUDE.csv".
// false: the archive or the client failed. A session that is not there (rotation) is skipped.
bool zipSession(ZipStreamWriter& zip, uint32_t session, uint8_t* buf, size_t bufSize) {
  SessionMetaSummary meta{};
  ZipCtx ctx{&zip, session, webReadSessionMeta(session, meta) ? webSessionStartUtcMs(meta) : 0, buf, bufSize};
  webForEachSessionFile(session, addToZip, &ctx);
  return !zip.failed();
}

esp_err_t getZip(httpd_req_t* req) {
  uint32_t session = 0;
  char all[4];
  const bool wantAll = webQueryValue(req, "all", all, sizeof(all)) && strcmp(all, "1") == 0;
  if (!wantAll && !webQuerySession(req, session)) return webSendError(req, "400 Bad Request", "session? all?");
  if (!wantAll && isCurrent(session)) return webSendError(req, "409 Conflict", "current session: pause the log first");

  auto* entries = static_cast<ZipStreamWriter::Entry*>(
    heap_caps_malloc(WEB_ZIP_FILES_MAX * sizeof(ZipStreamWriter::Entry), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  auto* buf = static_cast<uint8_t*>(malloc(1024));
  if (entries == nullptr || buf == nullptr) {
    heap_caps_free(entries);
    free(buf);
    return webSendError(req, "503 Service Unavailable", "no memory");
  }

  char disposition[64];
  if (wantAll) {
    snprintf(disposition, sizeof(disposition), "attachment; filename=\"mavtelem_logs.zip\"");
  } else {
    snprintf(disposition, sizeof(disposition), "attachment; filename=\"S%04" PRIu32 ".zip\"", session);
  }
  httpd_resp_set_type(req, "application/zip");
  httpd_resp_set_hdr(req, "Content-Disposition", disposition);

  const uint32_t t0 = millis();
  ChunkWriter out(req);
  ZipStreamWriter zip;
  bool ok = zip.begin(zipWrite, &out, entries, WEB_ZIP_FILES_MAX);
  if (wantAll) {
    uint32_t current = 0;
    const bool haveCurrent = webCurrentSession(current);
    fs::File root = webContext().logs->open("/");
    bool isDir = false;
    for (String name = root ? root.getNextFileName(&isDir) : String(); ok && name.length() > 0;
         name = root.getNextFileName(&isDir)) {
      uint32_t s = 0;
      if (isDir && logParseSessionDir(logBaseName(name.c_str()), s) && !(haveCurrent && s == current)) {
        ok = zipSession(zip, s, buf, 1024);
      }
    }
    if (root) root.close();
  } else {
    ok = ok && zipSession(zip, session, buf, 1024);
  }
  ok = ok && zip.finish();
  out.end();
  char label[16];
  snprintf(label, sizeof(label), wantAll ? "all" : "S%04" PRIu32, session);
  log_i("web: zip %s: %u files, %u KB, %u ms%s", label, unsigned(zip.fileCount()),
        unsigned(zip.bytesWritten() / 1024), unsigned(millis() - t0), ok ? "" : ", FAILED");

  heap_caps_free(entries);
  free(buf);
  return ESP_OK;
}

}  // namespace

void apiDownloadRegister(httpd_handle_t server) {
  const httpd_uri_t one = {"/api/file", HTTP_GET, getFile, nullptr};
  const httpd_uri_t archive = {"/api/zip", HTTP_GET, getZip, nullptr};
  httpd_register_uri_handler(server, &one);
  httpd_register_uri_handler(server, &archive);
}
