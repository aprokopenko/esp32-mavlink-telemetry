#include "handlers_registry.h"

#include "handlers/session_logger.h"

namespace {

SessionLogger s_sessionLogger;

TelemetryHandler* const HANDLERS[] = {
    &s_sessionLogger,
};

static_assert(sizeof(HANDLERS) / sizeof(HANDLERS[0]) <= HANDLERS_MAX, "too many handlers: increase HANDLERS_MAX");

}  // namespace

TelemetryHandler* const* handlersList() { return HANDLERS; }

size_t handlersCount() { return sizeof(HANDLERS) / sizeof(HANDLERS[0]); }
