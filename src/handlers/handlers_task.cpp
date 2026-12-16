#include "handlers_task.h"

#include <Arduino.h>

#include "config.h"
#include "handlers_registry.h"

namespace {

HandlerContext s_ctx;

void handlersTask(void*) {
  TelemetryHandler* const* handlers = handlersList();
  const size_t n = handlersCount();  // not more than HANDLERS_MAX (static_assert in the registry)

  // Handlers that started. A handler with a failed begin() is not polled.
  bool active[HANDLERS_MAX] = {};
  for (size_t i = 0; i < n; ++i) {
    if (handlers[i] == nullptr) continue;
    active[i] = handlers[i]->begin(s_ctx);
    if (!active[i]) log_e("handler %s: begin failed", handlers[i]->name());
  }

  TickType_t last = xTaskGetTickCount();
  for (;;) {
    const uint32_t now = millis();
    for (size_t i = 0; i < n; ++i) {
      if (active[i]) handlers[i]->poll(now);
    }
    vTaskDelayUntil(&last, pdMS_TO_TICKS(HANDLERS_TASK_PERIOD_MS));
  }
}

}  // namespace

bool handlersTaskStart(const HandlerContext& ctx) {
  s_ctx = ctx;
  const BaseType_t status = xTaskCreatePinnedToCore(handlersTask, "handlers", HANDLERS_TASK_STACK, nullptr,
                                                    HANDLERS_TASK_PRIO, nullptr, HANDLERS_TASK_CORE);
  return status == pdPASS;
}
