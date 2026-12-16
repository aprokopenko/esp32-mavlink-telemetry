#include "web_server.h"

#include <Arduino.h>
#include <stdarg.h>
#include <string.h>

#include "config.h"
#include "handlers/session_logger.h"
#include "log_paths.h"
#include "web_util.h"

namespace {

WebContext s_ctx;
httpd_handle_t s_server = nullptr;

const char* contentType(const char* path) {
  const char* dot = strrchr(path, '.');
  if (dot == nullptr) return "application/octet-stream";
  if (strcmp(dot, ".html") == 0) return "text/html; charset=utf-8";
  if (strcmp(dot, ".js") == 0) return "text/javascript; charset=utf-8";
  if (strcmp(dot, ".css") == 0) return "text/css; charset=utf-8";
  if (strcmp(dot, ".svg") == 0) return "image/svg+xml";
  if (strcmp(dot, ".ico") == 0) return "image/x-icon";
  if (strcmp(dot, ".json") == 0) return "application/json";
  return "application/octet-stream";
}

// GET /*: files of the www partition. "/" -> "/index.html".
esp_err_t getStaticFile(httpd_req_t* req) {
  char path[64];
  const char* uri = req->uri;
  const char* query = strchr(uri, '?');
  const size_t uriLen = query != nullptr ? size_t(query - uri) : strlen(uri);
  if (uriLen == 1) {
    strcpy(path, "/index.html");
  } else if (uriLen < sizeof(path)) {
    memcpy(path, uri, uriLen);
    path[uriLen] = '\0';
  } else {
    return webSendError(req, "404 Not Found", "not found");
  }
  if (strstr(path, "..") != nullptr) return webSendError(req, "404 Not Found", "not found");

  fs::File f = s_ctx.www->open(path, FILE_READ);
  if (!f || f.isDirectory()) return webSendError(req, "404 Not Found", "not found");

  httpd_resp_set_type(req, contentType(path));
  httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
  ChunkWriter out(req);
  uint8_t buf[512];
  size_t n;
  while ((n = f.read(buf, sizeof(buf))) > 0) {
    if (!out.write(buf, n)) break;
  }
  f.close();
  out.end();
  return ESP_OK;
}

}  // namespace

const WebContext& webContext() { return s_ctx; }

bool webQueryValue(httpd_req_t* req, const char* key, char* out, size_t len) {
  char query[128];
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK) return false;
  return httpd_query_key_value(query, key, out, len) == ESP_OK;
}

bool webQuerySession(httpd_req_t* req, uint32_t& session) {
  char value[16];
  if (!webQueryValue(req, "session", value, sizeof(value))) return false;
  return logParseSessionDir(value, session);
}

bool webCurrentSession(uint32_t& session) {
  const SessionLoggerStatus st = sessionLoggerStatus();
  if (!st.active) return false;
  session = st.session;
  return true;
}

esp_err_t webSendError(httpd_req_t* req, const char* status, const char* text) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain");
  httpd_resp_sendstr(req, text);
  return ESP_OK;
}

ChunkWriter::ChunkWriter(httpd_req_t* req) : _req(req), _buf(static_cast<char*>(malloc(WEB_CHUNK_SIZE))) {
  if (_buf == nullptr) _failed = true;
}

ChunkWriter::~ChunkWriter() { free(_buf); }

bool ChunkWriter::flush() {
  if (_failed) return false;
  if (_len == 0) return true;
  if (httpd_resp_send_chunk(_req, _buf, _len) != ESP_OK) _failed = true;
  _len = 0;
  return !_failed;
}

bool ChunkWriter::write(const void* data, size_t len) {
  const uint8_t* p = static_cast<const uint8_t*>(data);
  while (len > 0 && !_failed) {
    const size_t n = len < WEB_CHUNK_SIZE - _len ? len : WEB_CHUNK_SIZE - _len;
    memcpy(_buf + _len, p, n);
    _len += n;
    p += n;
    len -= n;
    if (_len == WEB_CHUNK_SIZE) flush();
  }
  return !_failed;
}

bool ChunkWriter::printf(const char* fmt, ...) {
  char line[256];
  va_list args;
  va_start(args, fmt);
  const int n = vsnprintf(line, sizeof(line), fmt, args);
  va_end(args);
  if (n < 0) return false;
  return write(line, static_cast<size_t>(n) < sizeof(line) ? static_cast<size_t>(n) : sizeof(line) - 1);
}

bool ChunkWriter::end() {
  flush();
  if (!_failed && httpd_resp_send_chunk(_req, nullptr, 0) != ESP_OK) _failed = true;
  return !_failed;
}

bool webServerStart(const WebContext& ctx) {
  s_ctx = ctx;
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.stack_size = WEB_TASK_STACK;
  cfg.task_priority = WEB_TASK_PRIO;
  cfg.core_id = WEB_TASK_CORE;
  cfg.max_uri_handlers = 16;
  cfg.lru_purge_enable = true;
  cfg.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_start(&s_server, &cfg) != ESP_OK) {
    log_e("web: server did not start");
    return false;
  }
  apiStatusRegister(s_server);
  apiSessionsRegister(s_server);
  apiDownloadRegister(s_server);
  apiControlRegister(s_server);
  // Last: the wildcard matches all other GET URIs.
  const httpd_uri_t files = {"/*", HTTP_GET, getStaticFile, nullptr};
  httpd_register_uri_handler(s_server, &files);
  log_i("web: server started");
  return true;
}
