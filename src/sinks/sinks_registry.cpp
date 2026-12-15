#include "sinks_registry.h"
#include "sinks/attitude_csv_sink.h"

namespace {

AttitudeCsvSink s_attitude;

TelemetrySink* const SINKS[] = {
    &s_attitude,
};

}  // namespace

TelemetrySink* const* sinksList() { return SINKS; }

size_t sinksCount() { return sizeof(SINKS) / sizeof(SINKS[0]); }
