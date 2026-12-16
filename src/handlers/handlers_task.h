#pragma once
// Handlers task: runs all handlers of the telemetry (handlers_registry.cpp).
// Calls begin() of each handler once, then poll() each HANDLERS_TASK_PERIOD_MS.

#include "telemetry_handler.h"

// The objects in ctx must live for the full program run. The task keeps a copy of ctx.
bool handlersTaskStart(const HandlerContext& ctx);
