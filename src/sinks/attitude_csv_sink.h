#pragma once
// Prototype sink: ATTITUDE -> /proto/ATTITUDE.csv. Stage 4 replaces it with the generic CSV logger.

#include "base_csv_sink.h"

class AttitudeCsvSink : public BaseCsvSink {
public:
  static constexpr const char* PATH = "/proto/ATTITUDE.csv";

  const char* name() const override { return "attitude_csv"; }
  void poll(uint32_t now_ms) override;

private:
  // Lines wait here and go to the file in one block.
  static constexpr size_t BUF_SIZE = 4096;
  // One CSV line of ATTITUDE is less than this.
  static constexpr size_t CSV_LINE_MAX = 160;

  void flush();

  char _buf[BUF_SIZE];
  size_t _len = 0;
  uint32_t _lastFlushMs = 0;
};
