#pragma once
// Frame stream from fc_link_task to the stream consumers: FrameRing in PSRAM with a FreeRTOS lock.
// Each consumer gets its own reader (own cursor): a slow consumer loses only its own frames and does not
// stop the FC link or the other consumers.

#include "app/rtos_lock.h"
#include "frame_ring.h"

class FrameStream {
public:
  static constexpr size_t MAX_READERS = 8;

  // Ring slots in PSRAM (~300 bytes each). Returns false when there is no memory.
  bool begin(size_t capacity);

  // Writer side (fc_link_task). Does not wait for the readers.
  void push(const Frame& f) { _ring.push(f); }

  // A new reader from the current end of the stream. nullptr when all MAX_READERS are in use.
  // Call it from one task only (setup or the handlers task: AbstractStreamConsumer::begin).
  FrameRingReader* openReader();

  uint64_t written() const { return _ring.written(); }
  size_t capacity() const { return _ring.capacity(); }

private:
  RtosLock _lock;
  FrameRing _ring{_lock};
  FrameRingReader _readers[MAX_READERS];
  size_t _readerCount = 0;
};
