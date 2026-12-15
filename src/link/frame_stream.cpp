#include "frame_stream.h"

#include <esp_heap_caps.h>

bool FrameStream::begin(size_t capacity) {
  if (_ring.capacity() != 0) return true;
  if (!_lock.begin()) return false;
  auto* slots = static_cast<Frame*>(heap_caps_calloc(capacity, sizeof(Frame), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (slots == nullptr) return false;
  _ring.begin(slots, capacity);
  return true;
}

FrameRingReader* FrameStream::openReader() {
  if (_readerCount == MAX_READERS) return nullptr;
  FrameRingReader* r = &_readers[_readerCount++];
  r->attach(_ring);
  return r;
}
