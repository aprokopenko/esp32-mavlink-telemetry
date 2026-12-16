#pragma once
// Outgoing frames to the FC. Producers in any task push a message (msgid + payload, see mavMessage()),
// fc_link_task pops it, sets sysid / compid / seq / CRC (MavEncoder) and writes it to the UART.
// So the UART has one writer, and a check of outgoing commands (later: phone whitelist) is in one place.
//
// Producers: later app_task (whitelisted commands from the web / phone).
// The own HEARTBEAT and the stream rate requests do not use the queue: they are made in fc_link_task
// (the requester needs each COMMAND_ACK and the link up / down), and fc_link_task sends them directly.

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "mav.h"

class TxQueue {
public:
  // Call before the tasks start. Returns false when there is no memory.
  bool begin(size_t depth);

  // Any task. Does not block. false: the queue is full, the message is dropped (counted in drops()).
  bool push(const mavlink_message_t& msg);

  // fc_link_task only. Does not block. false: no message.
  bool pop(mavlink_message_t& out);

  uint32_t drops() const { return _drops; }

private:
  QueueHandle_t _queue = nullptr;
  volatile uint32_t _drops = 0;
};
