#pragma once
// Handlers task: runs all handlers of the telemetry (handlers_registry.cpp).
// Calls begin() of each handler once, then poll() each HANDLERS_TASK_PERIOD_MS.

#include <FS.h>

#include "link/frame_stream.h"
#include "stream_rate_source.h"
#include "telemetry_store.h"

// The objects must live for the full program run.
bool handlersTaskStart(FrameStream& frames, fs::FS& logs, const TelemetryStore& store,
                       const StreamRateSource& rates);
