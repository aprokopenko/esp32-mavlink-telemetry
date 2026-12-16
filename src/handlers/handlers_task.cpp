#include "handlers_task.h"

#include <Arduino.h>

#include "config.h"
#include "handlers/attitude_csv_consumer.h"
#include "handlers_registry.h"

namespace {

struct TaskArgs {
  FrameStream* frames;
  fs::FS* logs;
  const TelemetryStore* store;
  const StreamRateSource* rates;
};
TaskArgs s_args;

// TODO(Prototype): remove after test passed boot btn processing
void testPrintCsv() {
  const char* path = AttitudeCsvConsumer::PATH;
  fs::File f = s_args.logs->open(path, FILE_READ);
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

void handlersTask(void*) {
  TelemetryHandler* const* handlers = handlersList();
  const size_t n = handlersCount();  // not more than HANDLERS_MAX (static_assert in the registry)

  // Handlers that started. A handler with a failed begin() is not polled.
  bool active[HANDLERS_MAX] = {};
  const HandlerContext ctx = {s_args.frames, s_args.logs, s_args.store, s_args.rates};
  for (size_t i = 0; i < n; ++i) {
    if (handlers[i] == nullptr) continue;
    active[i] = handlers[i]->begin(ctx);
    if (!active[i]) log_e("handler %s: begin failed", handlers[i]->name());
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
      if (active[i]) handlers[i]->poll(now);
    }

    vTaskDelayUntil(&last, pdMS_TO_TICKS(HANDLERS_TASK_PERIOD_MS));
  }
}

}  // namespace

bool handlersTaskStart(FrameStream& frames, fs::FS& logs, const TelemetryStore& store,
                       const StreamRateSource& rates) {
  s_args = { &frames, &logs, &store, &rates };
  BaseType_t status = xTaskCreatePinnedToCore(
    handlersTask, "handlers",
    HANDLERS_TASK_STACK,
    nullptr,
    HANDLERS_TASK_PRIO,
    nullptr,
    HANDLERS_TASK_CORE
  );
  return status == pdPASS;
}
