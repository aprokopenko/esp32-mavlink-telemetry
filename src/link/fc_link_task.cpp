#include "fc_link_task.h"
#include <Arduino.h>
#include "config.h"

namespace {

struct TaskArgs {
  ByteLink *link;
  FrameQueue *frames;
};
TaskArgs s_args;

void fcLinkTask(void *arg) {
  TaskArgs *a = static_cast<TaskArgs *>(arg);
  ByteLink *link = a->link;
  FrameQueue *frames = a->frames;

  uint32_t framesCnt = 0;
  uint32_t errsCnt = 0;
  uint32_t bytesCnt = 0;

  uint8_t buf[MAVLINK_MAX_PACKET_LEN];

  mavlink_message_t msg{};
  mavlink_status_t status{};

  uint32_t lastReportMs = 0;

  for (;;) {
    size_t len = link->read(buf, sizeof(buf));
    bytesCnt += len;

    if (len == 0) {
      vTaskDelay(pdMS_TO_TICKS(10));
    } else {
      for (size_t i = 0; i < len; i++) {
        if (mavlink_parse_char(MAVLINK_COMM_0, buf[i], &msg, &status)) {
          // if not v2 protocol, just reset msg/status
          if (msg.magic != MAVLINK_STX) {
            msg = {};
            status = {};
            continue;
          }

          Frame f = {
            static_cast<uint64_t>(esp_timer_get_time()),
            msg,
          };

          frames->push(f);
          framesCnt++;
        }

        errsCnt += status.packet_rx_drop_count;
      }
    }

    uint32_t nowMs = millis();
    if (nowMs - lastReportMs > 1000UL) {
      log_i("bytes %lu, frames %lu, errors %lu, queue drops %lu", bytesCnt, framesCnt, errsCnt, frames->drops());

      bytesCnt = 0;
      framesCnt = 0;
      errsCnt = 0;
      lastReportMs = nowMs;
    }
  }
}

}  // namespace

bool fcLinkTaskStart(ByteLink &link, FrameQueue &frames) {
  s_args = { &link, &frames };
  BaseType_t status = xTaskCreatePinnedToCore(
    fcLinkTask, "fc_link",
    FC_LINK_TASK_STACK,
    &s_args,
    FC_LINK_TASK_PRIO,
    nullptr,
    FC_LINK_TASK_CORE
  );

  return status == pdPASS;
}
