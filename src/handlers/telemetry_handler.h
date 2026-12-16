#pragma once
// A handler of the telemetry: anything that the handlers task runs.
// - AbstractStreamConsumer (abstract_stream_consumer.h): a handler that reads each frame of the stream
//   (CSV log, event log; later tlog, UDP, SD).
// - Other handlers read only the snapshot in the store (later: status, web inspector, LoRa).
// To add a handler: write the class and add it to handlers_registry.cpp.

#include <LittleFS.h>
#include <stdint.h>

#include "app/event_bus.h"
#include "app/settings.h"
#include "link/frame_stream.h"
#include "stream_rate_source.h"
#include "telemetry_store.h"

// What a handler can use. The objects live for the full program run. The handler keeps a copy.
struct HandlerContext {
  FrameStream* stream;          // frame stream: a consumer opens its own reader in begin()
  fs::LittleFSFS* logs;         // log partition, paths start at "/" (for example "/S0007/meta.txt")
  const TelemetryStore* store;  // snapshot: last frame and rate of each message, read only
  const StreamRateSource* rates;  // rate table: max rate of each message in the log
  Settings settings;              // read at start
  StartCounters counters;         // boot and session numbers of this start
  EventBus* deviceEvents;         // events from app_task (after it applied them); session logger only
};

class TelemetryHandler {
public:
  virtual ~TelemetryHandler() = default;
  virtual const char* name() const = 0;
  // Called once from the handlers task before the first poll(). false: the handler is not polled.
  virtual bool begin(const HandlerContext& ctx) = 0;
  // Called from the handlers task every HANDLERS_TASK_PERIOD_MS. Must not block for long.
  virtual void poll(uint32_t now_ms) = 0;
};
