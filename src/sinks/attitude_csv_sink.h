#pragma once
#include "base_csv_sink.h"

class AttitudeCsvSink : public BaseCsvSink {
public:
  const char* name() const override {
    return "attitude_csv";
  };

  // Called from the log task every LOG_TASK_PERIOD_MS. Must not block for long:
  // read the frames with timeout 0, write to the file in large blocks.
  void poll(uint32_t now_ms) override;

};
