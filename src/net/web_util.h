#pragma once
// Parts that the API files of the web server use together.

#include <FS.h>
#include <esp_http_server.h>
#include <stddef.h>
#include <stdint.h>

#include "session_meta.h"
#include "web_server.h"

const WebContext& webContext();

// Value of a query key ("?session=S0007"). false: no query or no key.
bool webQueryValue(httpd_req_t* req, const char* key, char* out, size_t len);

// "S0007" from the query key "session". false: no key or not a session name.
bool webQuerySession(httpd_req_t* req, uint32_t& session);

// The session that the logger writes now. false: no open session (paused or no link).
bool webCurrentSession(uint32_t& session);

// The first WEB_META_READ_MAX bytes of meta.txt of the session. false: no file or not a meta.txt.
bool webReadSessionMeta(uint32_t session, SessionMetaSummary& out);

// UTC of the session start: from its meta.txt anchor, or from the current anchor when the session
// is of this power on (same clock). 0 when not known.
uint64_t webSessionStartUtcMs(const SessionMetaSummary& meta);

// Each file of a session: the files in the session folder (meta.txt) and in its part folders.
// relName: "meta.txt" or "001/ATTITUDE.csv". part: 0 for a file in the session folder.
// The function returns false to stop. Returns false when the session folder is not there.
using SessionFileFn = bool (*)(void* ctx, const char* relName, uint32_t part, fs::File& file);
bool webForEachSessionFile(uint32_t session, SessionFileFn fn, void* ctx);

// Short text answer with an HTTP status, for example "409 Conflict".
esp_err_t webSendError(httpd_req_t* req, const char* status, const char* text);

// Response in HTTP chunks through a buffer (heap). Call end() at the end.
class ChunkWriter {
public:
  explicit ChunkWriter(httpd_req_t* req);
  ~ChunkWriter();
  ChunkWriter(const ChunkWriter&) = delete;
  ChunkWriter& operator=(const ChunkWriter&) = delete;

  bool write(const void* data, size_t len);
  bool printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  // Sends the rest and the last (empty) chunk. Returns false when an earlier send failed.
  bool end();
  bool failed() const { return _failed; }

private:
  bool flush();

  httpd_req_t* _req;
  char* _buf;
  size_t _len = 0;
  bool _failed = false;
};

// Registration of the API parts (web_server.cpp calls them).
void apiStatusRegister(httpd_handle_t server);
void apiSessionsRegister(httpd_handle_t server);
void apiDownloadRegister(httpd_handle_t server);
void apiControlRegister(httpd_handle_t server);
