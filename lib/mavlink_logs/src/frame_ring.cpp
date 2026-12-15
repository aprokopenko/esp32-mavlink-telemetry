#include "frame_ring.h"

void FrameRing::begin(Frame* slots, size_t capacity) {
  LockGuard g(_lock);
  _slots = slots;
  _capacity = slots != nullptr ? capacity : 0;
  _head = 0;
}

void FrameRing::push(const Frame& f) {
  LockGuard g(_lock);
  if (_capacity == 0) return;
  _slots[_head % _capacity] = f;
  _head++;
}

uint64_t FrameRing::written() const {
  LockGuard g(_lock);
  return _head;
}

bool FrameRing::read(uint64_t& cursor, uint64_t& lost, Frame& out) const {
  LockGuard g(_lock);
  if (cursor >= _head) return false;

  // The frames before head - capacity are written over.
  const uint64_t oldest = _head > _capacity ? _head - _capacity : 0;
  if (cursor < oldest) {
    lost += oldest - cursor;
    cursor = oldest;
  }

  out = _slots[cursor % _capacity];
  cursor++;
  return true;
}

void FrameRingReader::attach(FrameRing& ring) {
  _ring = &ring;
  _cursor = ring.written();
  _lost = 0;
}

bool FrameRingReader::next(Frame& out) { return _ring != nullptr && _ring->read(_cursor, _lost, out); }
