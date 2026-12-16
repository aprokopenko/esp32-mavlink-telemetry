#pragma once
// Web server (esp_http_server): the page from the www partition and the JSON API.
//
//   GET  /api/status                      link, logger, space, time anchor
//   GET  /api/sessions                    session folders with meta.txt values
//   GET  /api/files?session=S0007         files of a session
//   GET  /api/file?session=S0007&name=ATTITUDE.001.csv
//   GET  /api/zip?session=S0007 | ?all=1  ZIP (store); "all" is without the current session
//   POST /api/time?utc_ms=...             browser time -> time anchor
//   POST /api/log?action=pause|resume
//   POST /api/delete?session=S0007 | ?all=1
//
// The server only reads the log partition. Changes go as COMMAND events to app_task, then to the
// session logger (the only writer). The current session cannot be downloaded or deleted.

#include <LittleFS.h>

#include "app/event_bus.h"

struct WebContext {
  fs::LittleFSFS* logs;
  fs::LittleFSFS* www;
  EventBus* events;  // to app_task
};

// Starts the server task. The objects must live for the full program run.
bool webServerStart(const WebContext& ctx);
