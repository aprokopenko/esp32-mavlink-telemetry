#pragma once
// The list of all sinks. The log task calls them in this order.

#include <stddef.h>

#include "telemetry_sink.h"

TelemetrySink* const* sinksList();
size_t sinksCount();
