#include "stream_stats_consumer.h"

#include <Arduino.h>

#include "config.h"

bool StreamStatsConsumer::onBegin() {
  _writtenAtStart = _ctx.stream->written();
  return true;
}

void StreamStatsConsumer::onFrame(const Frame& f) {
  (void)f;
  _got++;
}

void StreamStatsConsumer::onPoll(uint32_t now_ms) {
  if (now_ms - _lastPrintMs < PROTO_STATUS_PERIOD_MS) return;
  _lastPrintMs = now_ms;

  // There can be a few new frames between the last next() and written(): compare with care.
  const uint64_t written = _ctx.stream->written() - _writtenAtStart;
  Serial.printf("--- stream (%u frames): written %llu, %s got %llu, lost %llu\n", unsigned(_ctx.stream->capacity()),
                (unsigned long long)written, name(), (unsigned long long)_got, (unsigned long long)lost());
}
