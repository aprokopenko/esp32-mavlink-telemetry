#pragma once
// Prototype sink. Stage 4 replaces it with the generic CSV logger.
// - ATTITUDE -> /proto/ATTITUDE.csv through csv_row (the file is new after each start);
// - the header and the first row of each new msgid -> Serial (check of csv_row on real data).

#include "base_csv_sink.h"
#include "csv_row.h"

class AttitudeCsvSink : public BaseCsvSink {
public:
  static constexpr const char* PATH = "/proto/ATTITUDE.csv";

  const char* name() const override { return "attitude_csv"; }
  bool begin(SinkContext& ctx) override;
  void poll(uint32_t now_ms) override;

private:
  // Lines wait here and go to the file in one block.
  static constexpr size_t BUF_SIZE = 4096;
  // msgids printed to Serial. More new msgids are not printed.
  static constexpr size_t SEEN_MAX = 64;

  void printFirst(const Frame& fr, const mavlink_message_info_t& info);
  void flush();

  char _buf[BUF_SIZE];
  size_t _len = 0;
  uint32_t _lastFlushMs = 0;
  bool _headerDone = false;

  char _line[CSV_ROW_MAX];
  uint32_t _seen[SEEN_MAX];
  size_t _seenCount = 0;
};
