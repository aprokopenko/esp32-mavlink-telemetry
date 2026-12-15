#pragma once
// FC link task: the only writer of the frame stream.
// Reads bytes from the ByteLink, parses MAVLink 2, gives each frame to the FrameStream (stream)
// and to the TelemetryStore (snapshot). The only writer of both.

#include "byte_link.h"
#include "frame_stream.h"
#include "telemetry_store.h"

// Starts the task. The objects must live for the full program run.
bool fcLinkTaskStart(ByteLink& link, FrameStream& frames, TelemetryStore& store);
