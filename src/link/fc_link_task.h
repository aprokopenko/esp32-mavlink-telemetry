#pragma once
// FC link task: the only reader and writer of the ByteLink.
// RX: parses MAVLink 2, gives each frame to the FrameStream (stream) and to the TelemetryStore
// (snapshot); the only writer of both. Watches the FC state (FcStateMonitor) and posts its events
// (link up / down, arm, mode, FC time) to the event bus.
// TX: own HEARTBEAT each MAV_HEARTBEAT_PERIOD_MS, stream rate requests (after each link up),
// and the messages from the TxQueue.

#include "app/event_bus.h"
#include "byte_link.h"
#include "frame_stream.h"
#include "stream_rate_source.h"
#include "telemetry_store.h"
#include "tx_queue.h"

// Link counters for other tasks (web status). The task updates them each second.
struct FcLinkStatus {
  float bytesPerSec;
  float framesPerSec;
  uint32_t frames;  // totals since the start
  uint32_t seqLost;
  uint32_t crcErrors;
  uint32_t rxOverflows;
  uint32_t v1Ignored;
};

// A copy. Any task.
FcLinkStatus fcLinkStatus();

// Starts the task. The objects must live for the full program run.
bool fcLinkTaskStart(ByteLink& link, FrameStream& frames, TelemetryStore& store, TxQueue& tx,
                    const StreamRateSource& rates, EventBus& events);
