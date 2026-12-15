#pragma once
// A handler that reads each frame of the stream with its own reader (own cursor, own lost count).
// A subclass gives onFrame() and, when it needs it, onBegin() / onPoll(). The read loop is here only.

#include "telemetry_handler.h"

class AbstractStreamConsumer : public TelemetryHandler {
public:
  // Opens the reader, then calls onBegin().
  bool begin(const HandlerContext& ctx) final;
  // Gives all new frames to onFrame(), then calls onPoll().
  void poll(uint32_t now_ms) final;

protected:
  virtual bool onBegin() { return true; }
  virtual void onFrame(const Frame& f) = 0;
  // After the frames of this poll: work by time (flush, print).
  virtual void onPoll(uint32_t now_ms) { (void)now_ms; }

  // Frames that this consumer did not get: it was too slow and the ring wrote over them.
  uint64_t lost() const { return _reader != nullptr ? _reader->lost() : 0; }

  HandlerContext _ctx{};

private:
  FrameSource* _reader = nullptr;
};
