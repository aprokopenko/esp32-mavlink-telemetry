// POST /api/time?utc_ms=...: browser time -> BROWSER_TIME event (time anchor, if no better one).
// POST /api/log?action=pause|resume
// POST /api/delete?session=S0007 | ?all=1
// All go as events to app_task. The answer is "accepted": the page sees the result in the status.

#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

#include "web_util.h"

namespace {

esp_err_t postEvent(httpd_req_t* req, DeviceEvent& ev) {
  ev.t_us = static_cast<uint64_t>(esp_timer_get_time());
  if (!webContext().events->post(ev)) return webSendError(req, "503 Service Unavailable", "event queue full");
  httpd_resp_set_type(req, "application/json");
  httpd_resp_sendstr(req, "{\"ok\":true}");
  return ESP_OK;
}

DeviceEvent command(DeviceCommand id, uint32_t session = 0) {
  DeviceEvent ev{};
  ev.type = DeviceEventType::COMMAND;
  ev.data.command.id = id;
  ev.data.command.session = session;
  return ev;
}

esp_err_t postTime(httpd_req_t* req) {
  char value[24];
  if (!webQueryValue(req, "utc_ms", value, sizeof(value))) return webSendError(req, "400 Bad Request", "utc_ms?");
  DeviceEvent ev{};
  ev.type = DeviceEventType::BROWSER_TIME;
  ev.data.time.utc_ms = strtoull(value, nullptr, 10);
  return postEvent(req, ev);
}

esp_err_t postLog(httpd_req_t* req) {
  char action[16];
  if (!webQueryValue(req, "action", action, sizeof(action))) return webSendError(req, "400 Bad Request", "action?");
  DeviceEvent ev;
  if (strcmp(action, "pause") == 0) {
    ev = command(DeviceCommand::LOG_PAUSE);
  } else if (strcmp(action, "resume") == 0) {
    ev = command(DeviceCommand::LOG_RESUME);
  } else {
    return webSendError(req, "400 Bad Request", "action: pause or resume");
  }
  return postEvent(req, ev);
}

esp_err_t postDelete(httpd_req_t* req) {
  char all[4];
  if (webQueryValue(req, "all", all, sizeof(all)) && strcmp(all, "1") == 0) {
    DeviceEvent ev = command(DeviceCommand::LOG_DELETE_ALL);
    return postEvent(req, ev);
  }
  uint32_t session = 0;
  if (!webQuerySession(req, session)) return webSendError(req, "400 Bad Request", "session? all?");
  uint32_t current = 0;
  if (webCurrentSession(current) && current == session) {
    return webSendError(req, "409 Conflict", "current session: pause the log first");
  }
  DeviceEvent ev = command(DeviceCommand::LOG_DELETE_SESSION, session);
  return postEvent(req, ev);
}

}  // namespace

void apiControlRegister(httpd_handle_t server) {
  const httpd_uri_t timeUri = {"/api/time", HTTP_POST, postTime, nullptr};
  const httpd_uri_t logUri = {"/api/log", HTTP_POST, postLog, nullptr};
  const httpd_uri_t deleteUri = {"/api/delete", HTTP_POST, postDelete, nullptr};
  httpd_register_uri_handler(server, &timeUri);
  httpd_register_uri_handler(server, &logUri);
  httpd_register_uri_handler(server, &deleteUri);
}
