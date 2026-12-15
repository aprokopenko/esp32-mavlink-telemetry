#pragma once
#include "telemetry_sink.h"

class BaseCsvSink : public TelemetrySink {
public:
  bool begin(SinkContext& ctx) override;

protected:
  SinkContext _ctx{};
};
