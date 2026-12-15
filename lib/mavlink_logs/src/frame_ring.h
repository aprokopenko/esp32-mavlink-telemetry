#pragma once
// Ring buffer of frames: one writer, many readers, each reader has its own cursor.
// - The writer never waits for a reader: when the ring is full, it writes over the oldest frame.
// - A reader that is too slow jumps to the oldest frame in the ring and counts the frames it lost.
// - A new reader starts at the current end: it gets only the frames written after attach().
// The lock is held only for the copy of one frame (~300 bytes).

#include <stddef.h>
#include <stdint.h>

#include "frame.h"
#include "lock.h"

class FrameRing {
public:
  explicit FrameRing(Lock& lock) : _lock(lock) {}

  // slots must live for the full program run. Call before the first push().
  void begin(Frame* slots, size_t capacity);

  // Writer.
  void push(const Frame& f);

  // Reader side (FrameRingReader keeps cursor and lost). Copies the frame number cursor to out and moves
  // the cursor. When that frame is written over, starts from the oldest frame and adds the skipped
  // frames to lost. Returns false when there is no new frame.
  bool read(uint64_t& cursor, uint64_t& lost, Frame& out) const;

  // Frames written since begin().
  uint64_t written() const;
  size_t capacity() const { return _capacity; }

private:
  Lock& _lock;
  Frame* _slots = nullptr;
  size_t _capacity = 0;
  uint64_t _head = 0;  // number of frames written; the next frame goes to _slots[_head % _capacity]
};

class FrameRingReader : public FrameSource {
public:
  // Start to read the ring from its current end.
  void attach(FrameRing& ring);

  // Does not block. Returns false when there is no new frame (or no ring).
  bool next(Frame& out) override;

  // Frames written over before this reader got them. Read it only from the reader task.
  uint64_t lost() const override { return _lost; }

private:
  FrameRing* _ring = nullptr;
  uint64_t _cursor = 0;  // number of the next frame to read
  uint64_t _lost = 0;
};
