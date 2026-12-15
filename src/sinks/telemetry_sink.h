#pragma once
// An output of the telemetry: CSV log, event log; later web inspector, LoRa, UDP, tlog, SD.
// To add an output: write a TelemetrySink class and add it to sinks_registry.cpp.

#include <FS.h>
#include <stdint.h>

#include "frame.h"
#include "telemetry_store.h"

// What a sink can use. The objects live for the full program run.
struct SinkContext {
  FrameSource* frames;           // own frame stream of this sink
  fs::FS* logs;                  // log partition, paths start at "/" (for example "/proto/ATTITUDE.csv")
  const TelemetryStore* store;   // snapshot: last frame and rate of each message (read only)
};

class TelemetrySink {
 public:
  virtual ~TelemetrySink() = default;
  virtual const char* name() const = 0;
  // Called once from the log task before the first poll().
  virtual bool begin(SinkContext& ctx) = 0;
  // Called from the log task every LOG_TASK_PERIOD_MS. Must not block for long:
  // read the frames with timeout 0, write to the file in large blocks.
  virtual void poll(uint32_t now_ms) = 0;
};
