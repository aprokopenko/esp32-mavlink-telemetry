#pragma once
// Prototype consumer. Stage 4 replaces it with the generic CSV logger (CsvLogConsumer).
// - ATTITUDE -> /proto/ATTITUDE.csv through csv_row (the file is new after each start);
// - the header and the first row of each new msgid -> Serial (check of csv_row on real data);
// - each PROTO_STATUS_PERIOD_MS: table of the messages from the store -> Serial, with the rate that
//   the RateLimiter (rate table, LOG_MAX_HZ_DEFAULT for other messages) would keep in the log.
//   The CSV file is not limited.

#include "config.h"
#include "csv_row.h"
#include "rate_limiter.h"
#include "abstract_stream_consumer.h"

class AttitudeCsvConsumer : public AbstractStreamConsumer {
public:
  static constexpr const char* PATH = "/proto/ATTITUDE.csv";

  const char* name() const override { return "attitude_csv"; }

protected:
  bool onBegin() override;
  void onFrame(const Frame& fr) override;
  void onPoll(uint32_t now_ms) override;

private:
  // Lines wait here and go to the file in one block.
  static constexpr size_t BUF_SIZE = 4096;
  // msgids printed to Serial. More new msgids are not printed.
  static constexpr size_t SEEN_MAX = 64;

  // Frames that the limiter keeps, for each key.
  struct Kept {
    uint8_t sysid;
    uint8_t compid;
    uint32_t msgid;
    uint32_t count;
    uint32_t prevCount;  // count at the last status print
  };

  void printFirst(const Frame& fr, const mavlink_message_info_t& info);
  void countKept(const Frame& fr);
  void printStatus(uint32_t now_ms);
  void flush();

  char _buf[BUF_SIZE];
  size_t _len = 0;
  uint32_t _lastFlushMs = 0;
  bool _headerDone = false;

  char _line[CSV_ROW_MAX];
  uint32_t _seen[SEEN_MAX];
  size_t _seenCount = 0;

  RateLimiter _limiter{nullptr, LOG_MAX_HZ_DEFAULT};  // the rate table is set in onBegin()
  Kept _kept[RateLimiter::MAX_KEYS];
  size_t _keptCount = 0;
  MsgStats _stats[TELEMETRY_STORE_CAPACITY];
  uint32_t _lastStatusMs = 0;
};
