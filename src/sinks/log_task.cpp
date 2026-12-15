#include "log_task.h"

#include <Arduino.h>

#include "config.h"
#include "sinks/attitude_csv_sink.h"
#include "sinks_registry.h"

namespace {

SinkContext s_ctx;

// TODO(Prototype): remove after test passed boot btn processing
void testPrintCsv() {
  const char* path = AttitudeCsvSink::PATH;
  fs::File f = s_ctx.logs->open(path, FILE_READ);
  if (!f) {
    log_w("no file %s", path);
    return;
  }

  Serial.printf("--- %s ---\n", path);

  uint8_t buf[512];
  size_t n;
  while ((n = f.read(buf, sizeof(buf))) > 0) Serial.write(buf, n);

  f.close();

  Serial.println("--- end of file ---");
}

void logTask(void*) {
  TelemetrySink* const* sinks = sinksList();
  const size_t n = sinksCount();

  for (size_t i = 0; i < n; ++i) {
    if (sinks[i] == nullptr) continue;
    // Now all sinks share one FrameQueue, so only one sink can read frames.
    // Later each sink gets its own ring cursor here.
    if (!sinks[i]->begin(s_ctx)) {
      log_e("sink %s: begin failed", sinks[i]->name());
    }
  }

  // TODO(Prototype): remove after test passed boot btn processing
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
  uint32_t nowMs = 0, lastClickMs = 0;
  uint8_t lastValueBtn = HIGH;

  TickType_t last = xTaskGetTickCount();
  for (;;) {

    // TODO(Prototype): remove after test passed boot btn processing
    nowMs = millis();
    if (nowMs - lastClickMs > 50) {
      uint8_t nowValue = digitalRead(BOOT_BUTTON_PIN);

      if (nowValue == LOW && nowValue != lastValueBtn) {
        lastClickMs = nowMs;

        testPrintCsv();
      }
      lastValueBtn = nowValue;
    }

    const uint32_t now = millis();
    for (size_t i = 0; i < n; ++i) {
      if (sinks[i] != nullptr) sinks[i]->poll(now);
    }

    vTaskDelayUntil(&last, pdMS_TO_TICKS(LOG_TASK_PERIOD_MS));
  }
}

}  // namespace

bool logTaskStart(FrameSource& frames, fs::FS& logs, const TelemetryStore& store) {
  s_ctx = { &frames, &logs, &store };
  BaseType_t status = xTaskCreatePinnedToCore(
    logTask, "log",
    LOG_TASK_STACK,
    nullptr,
    LOG_TASK_PRIO,
    nullptr,
    LOG_TASK_CORE
  );
  return status == pdPASS;
}
