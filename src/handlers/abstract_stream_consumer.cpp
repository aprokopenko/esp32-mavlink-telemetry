#include "abstract_stream_consumer.h"

#include <Arduino.h>

bool AbstractStreamConsumer::begin(const HandlerContext& ctx) {
  _ctx = ctx;
  _reader = _ctx.stream->openReader();
  if (_reader == nullptr) {
    log_e("%s: no free stream reader (max %u)", name(), unsigned(FrameStream::MAX_READERS));
    return false;
  }
  return onBegin();
}

void AbstractStreamConsumer::poll(uint32_t now_ms) {
  Frame f;
  while (_reader->next(f)) onFrame(f);
  onPoll(now_ms);
}
