// Init and task start only. No logic in loop().

#include <Arduino.h>

#include "config.h"
#include "link/fc_link_task.h"
#include "link/frame_queue.h"
#include "link/uart_link.h"
#include "sinks/log_task.h"
#include "storage/fs_mount.h"

namespace {
FrameQueue s_frames;
UartLink s_link(FC_UART_NUM, FC_TX_PIN, FC_RX_PIN, FC_BAUD, FC_RX_BUFFER_SIZE);
}  // namespace

void setup() {
  Serial.begin(115200);
  // Arduino log output (log_e, log_i, ...) to native USB, not to UART0.
  // UART0 is the FC link in the SITL env.
  Serial.setDebugOutput(true);
  delay(1500);  // time for the USB monitor to connect

  Serial.printf("\nmavlink-telemetry: build %s %s, FC UART%u RX=%d TX=%d %lu baud\n", __DATE__,
                __TIME__, FC_UART_NUM, FC_RX_PIN, FC_TX_PIN, (unsigned long)FC_BAUD);
  Serial.printf("heap: %u KB free, PSRAM: %u KB free\n", unsigned(ESP.getFreeHeap() / 1024),
                unsigned(ESP.getFreePsram() / 1024));

  const bool logsOk = fsMountAll();
  fsPrintInfo();

  if (!s_frames.begin(FRAME_QUEUE_DEPTH)) {
    log_e("frame queue: no memory, stop");
    return;
  }

  if (!s_link.begin()) log_e("FC UART%u: begin failed", FC_UART_NUM);
  if (!fcLinkTaskStart(s_link, s_frames)) log_e("fc_link task: start failed");

  if (!logsOk) {
    log_e("no log partition: log task not started");
  } else if (!logTaskStart(s_frames, logFS)) {
    log_e("log task: start failed");
  }
}

void loop() {
  // All work is in the tasks.
  vTaskDelete(nullptr);
}
