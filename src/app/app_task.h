#pragma once
// App task: the only owner of DeviceState. Takes the events from the event bus one by one,
// changes the state, and prints each event to Serial (stage 4: also to events.csv).

#include "device_state.h"
#include "event_bus.h"

// Starts the task. The bus must live for the full program run.
// settings and counters are the first values of the state (read in setup()).
bool appTaskStart(EventBus& bus, const Settings& settings, const StartCounters& counters);

// A copy of the current state. Any task, after appTaskStart().
DeviceState deviceState();
