#pragma once
// The list of all handlers. The handlers task calls them in this order.

#include <stddef.h>

#include "telemetry_handler.h"

// Max number of handlers in the list (size of the state table in the handlers task).
constexpr size_t HANDLERS_MAX = 16;

TelemetryHandler* const* handlersList();
size_t handlersCount();
