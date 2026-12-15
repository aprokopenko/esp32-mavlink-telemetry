#include "fc_link_task.h"

#include <Arduino.h>
#include <inttypes.h>

#include "config.h"
#include "mav_parser.h"

namespace {

struct TaskArgs {
  ByteLink* link;
  FrameQueue* frames;
  TelemetryStore* store;
};
TaskArgs s_args;

MavParser s_parser;

// Prints the counters of the last period (difference of two snapshots).
void report(const ParserStats& now, const ParserStats& prev, uint32_t queueDrops) {
  log_i("link: bytes %" PRIu32 ", frames %" PRIu32 ", seq_lost %" PRIu32 ", crc %" PRIu32 ", unknown %" PRIu32 ", v1 %" PRIu32 ", queue drops %" PRIu32, now.bytes - prev.bytes, now.frames - prev.frames, now.seq_lost - prev.seq_lost, now.crc_errors - prev.crc_errors, now.unknown_msgid - prev.unknown_msgid, now.v1_ignored - prev.v1_ignored, queueDrops);
}

void fcLinkTask(void* arg) {
  const TaskArgs* a = static_cast<const TaskArgs*>(arg);
  ByteLink* link = a->link;
  FrameQueue* frames = a->frames;
  TelemetryStore* store = a->store;

  uint8_t buf[256];
  Frame frame;
  ParserStats prev{};
  uint32_t prevQueueDrops = 0;
  uint32_t lastReportMs = millis();

  for (;;) {
    const size_t len = link->read(buf, sizeof(buf));
    if (len == 0) {
      vTaskDelay(pdMS_TO_TICKS(FC_LINK_POLL_MS));
    } else {
      // One time for all frames of this block: the error is not more than FC_LINK_POLL_MS.
      const uint64_t t_us = static_cast<uint64_t>(esp_timer_get_time());
      for (size_t i = 0; i < len; ++i) {
        if (s_parser.push(buf[i], frame.msg)) {
          frame.t_us = t_us;
          frames->push(frame);
          store->update(frame);
        }
      }
    }
    store->tick(static_cast<uint64_t>(esp_timer_get_time()));

    const uint32_t nowMs = millis();
    if (nowMs - lastReportMs >= FC_LINK_REPORT_MS) {
      const ParserStats& st = s_parser.stats();
      const uint32_t queueDrops = frames->drops();
      report(st, prev, queueDrops - prevQueueDrops);
      prev = st;
      prevQueueDrops = queueDrops;
      lastReportMs = nowMs;
    }
  }
}

}  // namespace

bool fcLinkTaskStart(ByteLink& link, FrameQueue& frames, TelemetryStore& store) {
  s_args = { &link, &frames, &store };
  const BaseType_t status = xTaskCreatePinnedToCore(
    fcLinkTask,
    "fc_link",
    FC_LINK_TASK_STACK,
    &s_args,
    FC_LINK_TASK_PRIO,
    nullptr,
    FC_LINK_TASK_CORE
  );
  return status == pdPASS;
}
