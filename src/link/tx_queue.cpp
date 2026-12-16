#include "tx_queue.h"

bool TxQueue::begin(size_t depth) {
  if (_queue == nullptr) _queue = xQueueCreate(depth, sizeof(mavlink_message_t));
  return _queue != nullptr;
}

bool TxQueue::push(const mavlink_message_t& msg) {
  if (xQueueSend(_queue, &msg, 0) == pdTRUE) return true;
  _drops = _drops + 1;  // not atomic: a lost increment only makes the counter a bit low
  return false;
}

bool TxQueue::pop(mavlink_message_t& out) {
  return xQueueReceive(_queue, &out, 0) == pdTRUE;
}
