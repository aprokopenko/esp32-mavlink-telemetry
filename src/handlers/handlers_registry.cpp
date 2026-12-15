#include "handlers_registry.h"

#include "handlers/attitude_csv_consumer.h"
#include "handlers/stream_stats_consumer.h"

namespace {

AttitudeCsvConsumer s_attitudeCsv;
StreamStatsConsumer s_streamStats;

TelemetryHandler* const HANDLERS[] = {
    &s_attitudeCsv,
    &s_streamStats,
};

static_assert(sizeof(HANDLERS) / sizeof(HANDLERS[0]) <= HANDLERS_MAX, "too many handlers: increase HANDLERS_MAX");

}  // namespace

TelemetryHandler* const* handlersList() { return HANDLERS; }

size_t handlersCount() { return sizeof(HANDLERS) / sizeof(HANDLERS[0]); }
