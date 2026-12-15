#pragma once
// Prototype consumer (stage 2d): the second reader of the frame stream. It only counts the frames.
// Each PROTO_STATUS_PERIOD_MS it prints: frames written to the stream, frames it got, frames it lost.
// When no frame is lost: got == written after its start.

#include "abstract_stream_consumer.h"

class StreamStatsConsumer : public AbstractStreamConsumer {
public:
  const char* name() const override { return "stream_stats"; }

protected:
  bool onBegin() override;
  void onFrame(const Frame& f) override;
  void onPoll(uint32_t now_ms) override;

private:
  uint64_t _got = 0;
  uint64_t _writtenAtStart = 0;
  uint32_t _lastPrintMs = 0;
};
