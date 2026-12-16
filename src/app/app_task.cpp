#include "app_task.h"

#include <Arduino.h>
#include <inttypes.h>
#include <time.h>

#include "boot_button.h"
#include "config.h"
#include "rtos_lock.h"

namespace {

EventBus* s_bus = nullptr;
EventBus* s_loggerEvents = nullptr;
DeviceState s_state{};
// The writer (app_task) changes s_state under the lock; readers copy it under the lock.
RtosLock s_stateLock;
BootButton s_button(BOOT_BUTTON_PIN, BOOT_DEBOUNCE_MS, BOOT_LONG_PRESS_MS);

// "2026-12-16 12:34:56.789 UTC"
void formatUtc(uint64_t utc_ms, char* out, size_t len) {
  const time_t sec = static_cast<time_t>(utc_ms / 1000);
  struct tm tm;
  gmtime_r(&sec, &tm);
  const size_t n = strftime(out, len, "%Y-%m-%d %H:%M:%S", &tm);
  snprintf(out + n, len - n, ".%03u UTC", unsigned(utc_ms % 1000));
}

// Changes the state for one event. Under the lock: no Serial output here.
// Returns true when the time anchor changed.
bool apply(const DeviceEvent& ev) {
  switch (ev.type) {
    case DeviceEventType::LINK_UP:
      s_state.linkUp = true;
      s_state.fcSysid = ev.data.link.sysid;
      s_state.fcCompid = ev.data.link.compid;
      s_state.fcMavType = ev.data.link.mavType;
      s_state.fcAutopilot = ev.data.link.autopilot;
      s_state.armed = ev.data.link.armed;
      s_state.mode = ev.data.link.mode;
      return false;
    case DeviceEventType::LINK_DOWN:
      s_state.linkUp = false;
      return false;
    case DeviceEventType::ARMED:
      s_state.armed = true;
      return false;
    case DeviceEventType::DISARMED:
      s_state.armed = false;
      return false;
    case DeviceEventType::MODE_CHANGED:
      s_state.mode = ev.data.mode.to;
      return false;
    case DeviceEventType::FC_TIME:
      return s_state.timeAnchor.offer(TimeSource::FC, ev.data.time.utc_ms, ev.t_us);
    case DeviceEventType::BROWSER_TIME:
      return s_state.timeAnchor.offer(TimeSource::BROWSER, ev.data.time.utc_ms, ev.t_us);
    case DeviceEventType::COMMAND:
      if (ev.data.command.id == DeviceCommand::LOG_PAUSE) s_state.logPaused = true;
      if (ev.data.command.id == DeviceCommand::LOG_RESUME) {
        s_state.logPaused = false;
        s_state.counters.session = ev.data.command.session;
      }
      return false;
  }
  return false;
}

// Makes a command ready to apply. Returns false when it changes nothing (pause when paused).
// LOG_PAUSE_TOGGLE -> LOG_PAUSE / LOG_RESUME. LOG_RESUME gets the number of the new session (NVS).
bool prepareCommand(DeviceEvent& ev) {
  DeviceEvent::Command& cmd = ev.data.command;
  if (cmd.id == DeviceCommand::LOG_PAUSE_TOGGLE) {
    cmd.id = s_state.logPaused ? DeviceCommand::LOG_RESUME : DeviceCommand::LOG_PAUSE;
  }
  if (cmd.id == DeviceCommand::LOG_PAUSE && s_state.logPaused) return false;
  if (cmd.id == DeviceCommand::LOG_RESUME) {
    if (!s_state.logPaused) return false;
    cmd.session = sessionCounterNext();
    if (cmd.session == 0) {
      // NVS failed: go on with the next number, but it can be used again after a restart.
      cmd.session = s_state.counters.session + 1;
      log_e("session counter: NVS write failed, session %" PRIu32 " is not saved", cmd.session);
    }
  }
  return true;
}

void print(const DeviceEvent& ev, bool anchorChanged) {
  const double t_s = double(ev.t_us) / 1e6;
  const char* name = deviceEventTypeName(ev.type);
  char utc[40];

  switch (ev.type) {
    case DeviceEventType::LINK_UP:
    case DeviceEventType::LINK_DOWN: {
      const DeviceEvent::Link& l = ev.data.link;
      log_i("event %.3f s %s: FC %u/%u, MAV_TYPE %u, MAV_AUTOPILOT %u, armed %u, mode %" PRIu32, t_s, name, l.sysid,
            l.compid, l.mavType, l.autopilot, l.armed, l.mode);
      break;
    }
    case DeviceEventType::ARMED:
    case DeviceEventType::DISARMED:
      log_i("event %.3f s %s: mode %" PRIu32, t_s, name, ev.data.mode.to);
      break;
    case DeviceEventType::MODE_CHANGED:
      log_i("event %.3f s %s: %" PRIu32 " -> %" PRIu32, t_s, name, ev.data.mode.from, ev.data.mode.to);
      break;
    case DeviceEventType::FC_TIME:
    case DeviceEventType::BROWSER_TIME:
      formatUtc(ev.data.time.utc_ms, utc, sizeof(utc));
      log_i("event %.3f s %s: %s", t_s, name, utc);
      break;
    case DeviceEventType::COMMAND:
      if (ev.data.command.id == DeviceCommand::LOG_RESUME) {
        log_i("event %.3f s %s: %s, new session %" PRIu32, t_s, name, deviceCommandName(ev.data.command.id),
              ev.data.command.session);
      } else if (ev.data.command.id == DeviceCommand::LOG_DELETE_SESSION) {
        log_i("event %.3f s %s: %s S%04" PRIu32, t_s, name, deviceCommandName(ev.data.command.id),
              ev.data.command.session);
      } else {
        log_i("event %.3f s %s: %s", t_s, name, deviceCommandName(ev.data.command.id));
      }
      break;
  }

  if (anchorChanged) {
    formatUtc(s_state.timeAnchor.utcMs(), utc, sizeof(utc));  // app_task is the writer: no lock to read
    log_i("time anchor: %s at t %.3f s, source %s", utc, double(s_state.timeAnchor.tUs()) / 1e6,
          timeSourceName(s_state.timeAnchor.source()));
  }
}

DeviceEvent commandEvent(DeviceCommand id) {
  DeviceEvent ev{};
  ev.type = DeviceEventType::COMMAND;
  ev.t_us = static_cast<uint64_t>(esp_timer_get_time());
  ev.data.command.id = id;
  return ev;
}

void handle(DeviceEvent& ev);

// Delete all: pause (it closes the session), delete, then resume with a new session when the log
// was not paused before. The logger gets the three commands in this order.
void handleDeleteAll(DeviceEvent& ev) {
  const bool wasPaused = s_state.logPaused;
  if (!wasPaused) {
    DeviceEvent pause = commandEvent(DeviceCommand::LOG_PAUSE);
    handle(pause);
  }
  print(ev, false);
  s_loggerEvents->post(ev);
  if (!wasPaused) {
    DeviceEvent resume = commandEvent(DeviceCommand::LOG_RESUME);
    handle(resume);
  }
}

// One event: apply, print, give to the logger.
void handle(DeviceEvent& ev) {
  if (ev.type == DeviceEventType::COMMAND && ev.data.command.id == DeviceCommand::LOG_DELETE_ALL) {
    handleDeleteAll(ev);
    return;
  }
  // app_task is the only writer of s_state: prepareCommand() reads it without the lock.
  if (ev.type == DeviceEventType::COMMAND && !prepareCommand(ev)) return;

  s_stateLock.lock();
  const bool anchorChanged = apply(ev);
  s_stateLock.unlock();
  // The print of the diagnostic command is the files list itself.
  if (!(ev.type == DeviceEventType::COMMAND && ev.data.command.id == DeviceCommand::LOG_PRINT_FILES)) {
    print(ev, anchorChanged);
  }
  s_loggerEvents->post(ev);
}

void appTask(void*) {
  DeviceEvent ev;
  uint32_t lastDrops = 0;
  uint32_t lastLoggerDrops = 0;
  s_button.begin();
  for (;;) {
    switch (s_button.poll(millis())) {
      case BootButton::Press::SHORT:
        ev = commandEvent(DeviceCommand::LOG_PAUSE_TOGGLE);
        handle(ev);
        break;
      case BootButton::Press::LONG:
        ev = commandEvent(DeviceCommand::LOG_PRINT_FILES);
        handle(ev);
        break;
      case BootButton::Press::NONE:
        break;
    }

    if (!s_bus->wait(ev, APP_TASK_WAIT_MS)) continue;
    handle(ev);

    const uint32_t drops = s_bus->drops();
    if (drops != lastDrops) {
      log_w("event bus: %" PRIu32 " events dropped (queue full)", drops - lastDrops);
      lastDrops = drops;
    }
    const uint32_t loggerDrops = s_loggerEvents->drops();
    if (loggerDrops != lastLoggerDrops) {
      log_w("logger events: %" PRIu32 " events dropped (queue full)", loggerDrops - lastLoggerDrops);
      lastLoggerDrops = loggerDrops;
    }
  }
}

}  // namespace

bool appTaskStart(EventBus& bus, const Settings& settings, const StartCounters& counters, EventBus& loggerEvents) {
  if (!s_stateLock.begin()) return false;
  s_bus = &bus;
  s_loggerEvents = &loggerEvents;
  s_state.settings = settings;
  s_state.counters = counters;
  const BaseType_t status =
    xTaskCreatePinnedToCore(appTask, "app", APP_TASK_STACK, nullptr, APP_TASK_PRIO, nullptr, APP_TASK_CORE);
  return status == pdPASS;
}

DeviceState deviceState() {
  s_stateLock.lock();
  const DeviceState copy = s_state;
  s_stateLock.unlock();
  return copy;
}
