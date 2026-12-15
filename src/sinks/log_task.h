#pragma once
// Log task: calls begin() once and then poll() of each registered sink.

#include <FS.h>

#include "frame.h"
#include "telemetry_store.h"

// frames: the frame stream for the sinks. One reader now (see FrameQueue).
bool logTaskStart(FrameSource& frames, fs::FS& logs, const TelemetryStore& store);
