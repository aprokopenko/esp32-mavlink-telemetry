// Init and task start only. No logic in loop().

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "app/app_task.h"
#include "app/event_bus.h"
#include "app/log_output.h"
#include "app/settings.h"
#include "app/rtos_lock.h"
#include "config.h"
#include "link/fc_link_task.h"
#include "link/frame_stream.h"
#include "link/tx_queue.h"
#include "link/uart_link.h"
#include "stream_rate_table.h"
#include "handlers/handlers_task.h"
#include "net/web_server.h"
#include "net/wifi_ap.h"
#include "storage/fs_mount.h"
#include "telemetry_store.h"

namespace {
FrameStream s_frames;
UartLink s_link(FC_UART_NUM, FC_TX_PIN, FC_RX_PIN, FC_BAUD, FC_RX_BUFFER_SIZE, FC_TX_BUFFER_SIZE);
TxQueue s_txQueue;
EventBus s_events;
EventBus s_loggerEvents;  // app_task -> session logger
const ConstStreamRates s_streamRates(STREAM_RATE_GROUPS, STREAM_RATE_GROUP_COUNT);
RtosLock s_telemetryStoreLock;
TelemetryStore s_telemetryStore(s_telemetryStoreLock, TELEMETRY_STORE_RATE_WINDOW_MS);

// Store slots in PSRAM (~20 KB). Returns false when there is no memory.
bool telemetryStoreBegin() {
  if (!s_telemetryStoreLock.begin()) return false;
  auto* slots = static_cast<TelemetryStore::Slot*>(
    heap_caps_calloc(TELEMETRY_STORE_CAPACITY, sizeof(TelemetryStore::Slot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (slots == nullptr) return false;
  s_telemetryStore.begin(slots, TELEMETRY_STORE_CAPACITY);
  return true;
}
}  // namespace

void setup() {
  Serial.begin(115200);
  // Arduino log output (log_e, log_i, ...) to native USB, not to UART0.
  // UART0 is the FC link in the SITL env.
  Serial.setDebugOutput(true);
  logOutputToSerial();
  delay(1500);  // time for the USB monitor to connect

  Serial.printf("\nmavlink-telemetry: build %s %s, FC UART%u RX=%d TX=%d %lu baud\n", __DATE__,
                __TIME__, FC_UART_NUM, FC_RX_PIN, FC_TX_PIN, (unsigned long)FC_BAUD);
  Serial.printf("heap: %u KB free, PSRAM: %u KB free\n", unsigned(ESP.getFreeHeap() / 1024),
                unsigned(ESP.getFreePsram() / 1024));

  const bool logsOk = fsMountAll();
  fsPrintInfo();

  if (!s_frames.begin(FRAME_RING_CAPACITY)) {
    log_e("frame stream: no memory, stop");
    return;
  }
  if (!telemetryStoreBegin()) {
    log_e("telemetry store: no memory, stop");
    return;
  }

  if (!s_txQueue.begin(TX_QUEUE_DEPTH)) {
    log_e("tx queue: no memory, stop");
    return;
  }

  if (!s_events.begin(EVENT_BUS_DEPTH) || !s_loggerEvents.begin(EVENT_BUS_DEPTH)) {
    log_e("event bus: no memory, stop");
    return;
  }
  StartCounters counters;
  if (!startCountersNext(counters)) log_e("start counters: NVS error, numbers are not saved");
  log_i("boot #%u, session #%u", unsigned(counters.boot), unsigned(counters.session));
  const Settings settings = settingsLoad();

  // Before the FC link task: it posts the events.
  if (!appTaskStart(s_events, settings, counters, s_loggerEvents)) log_e("app task: start failed");

  if (!s_link.begin()) log_e("FC UART%u: begin failed", FC_UART_NUM);
  if (!fcLinkTaskStart(s_link, s_frames, s_telemetryStore, s_txQueue, s_streamRates, s_events)) log_e("fc_link task: start failed");

  if (!logsOk) {
    log_e("no log partition: handlers task not started");
  } else if (!handlersTaskStart(HandlerContext{&s_frames, &logFS, &s_telemetryStore, &s_streamRates, settings,
                                               counters, &s_loggerEvents})) {
    log_e("handlers task: start failed");
  }

  if (!wifiApStart()) {
    log_e("wifi: no AP, no web");
  } else if (!logsOk || !webServerStart(WebContext{&logFS, &wwwFS, &s_events})) {
    log_e("web: not started");
  }
}

void loop() {
  // All work is in the tasks.
  vTaskDelete(nullptr);
}
