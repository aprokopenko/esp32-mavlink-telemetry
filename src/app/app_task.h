#pragma once
// App task: the only owner of DeviceState. Takes the events from the event bus one by one,
// changes the state, prints each event to Serial, and gives it to the session logger.
// It also polls the BOOT button: short press = COMMAND LOG_PAUSE_TOGGLE, long press = LOG_PRINT_FILES.

#include "device_state.h"
#include "event_bus.h"

// Starts the task. The bus must live for the full program run.
// settings and counters are the first values of the state (read in setup()).
// loggerEvents: each event goes there after app_task applied it (to the session logger).
bool appTaskStart(EventBus& bus, const Settings& settings, const StartCounters& counters, EventBus& loggerEvents);

// A copy of the current state. Any task, after appTaskStart().
DeviceState deviceState();
