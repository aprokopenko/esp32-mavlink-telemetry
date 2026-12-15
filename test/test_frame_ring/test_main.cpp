// Host tests for FrameRing: pio test -e native -f test_frame_ring

#include <unity.h>

#include "frame_ring.h"

namespace {

constexpr size_t CAP = 8;
Frame s_slots[CAP];

// t_us = frame number: the reader can check the order.
void pushN(FrameRing& ring, uint64_t from, uint64_t count) {
  for (uint64_t i = 0; i < count; ++i) {
    Frame f{};
    f.t_us = from + i;
    ring.push(f);
  }
}

// Reads all available frames. Checks that t_us goes up by 1. Returns the count; first = t_us of the first.
size_t readAll(FrameRingReader& r, uint64_t* first = nullptr) {
  Frame f;
  size_t n = 0;
  uint64_t prev = 0;
  while (r.next(f)) {
    if (n == 0 && first != nullptr) *first = f.t_us;
    if (n > 0) TEST_ASSERT_EQUAL_UINT64(prev + 1, f.t_us);
    prev = f.t_us;
    n++;
  }
  return n;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_reader_gets_frames_in_order() {
  NullLock lock;
  FrameRing ring(lock);
  ring.begin(s_slots, CAP);
  FrameRingReader r;
  r.attach(ring);

  pushN(ring, 100, 5);
  uint64_t first = 0;
  TEST_ASSERT_EQUAL_size_t(5, readAll(r, &first));
  TEST_ASSERT_EQUAL_UINT64(100, first);
  TEST_ASSERT_EQUAL_UINT64(0, r.lost());

  Frame f;
  TEST_ASSERT_FALSE(r.next(f));  // nothing new
}

static void test_new_reader_starts_at_end() {
  NullLock lock;
  FrameRing ring(lock);
  ring.begin(s_slots, CAP);
  pushN(ring, 0, 5);

  FrameRingReader r;
  r.attach(ring);
  TEST_ASSERT_EQUAL_size_t(0, readAll(r));
  pushN(ring, 5, 2);
  uint64_t first = 0;
  TEST_ASSERT_EQUAL_size_t(2, readAll(r, &first));
  TEST_ASSERT_EQUAL_UINT64(5, first);
}

static void test_readers_are_independent() {
  NullLock lock;
  FrameRing ring(lock);
  ring.begin(s_slots, CAP);
  FrameRingReader a;
  FrameRingReader b;
  a.attach(ring);
  b.attach(ring);

  pushN(ring, 0, 6);
  TEST_ASSERT_EQUAL_size_t(6, readAll(a));
  pushN(ring, 6, 2);
  TEST_ASSERT_EQUAL_size_t(2, readAll(a));
  TEST_ASSERT_EQUAL_size_t(8, readAll(b));  // b did not read yet: still all 8 (= capacity)
  TEST_ASSERT_EQUAL_UINT64(0, a.lost());
  TEST_ASSERT_EQUAL_UINT64(0, b.lost());
}

static void test_slow_reader_loses_oldest() {
  NullLock lock;
  FrameRing ring(lock);
  ring.begin(s_slots, CAP);
  FrameRingReader r;
  r.attach(ring);

  pushN(ring, 0, CAP + 3);  // 3 frames more than the ring holds
  uint64_t first = 0;
  TEST_ASSERT_EQUAL_size_t(CAP, readAll(r, &first));
  TEST_ASSERT_EQUAL_UINT64(3, first);  // frames 0..2 are written over
  TEST_ASSERT_EQUAL_UINT64(3, r.lost());

  // After the jump the reader is in sync again.
  pushN(ring, CAP + 3, 2);
  TEST_ASSERT_EQUAL_size_t(2, readAll(r));
  TEST_ASSERT_EQUAL_UINT64(3, r.lost());
}

static void test_reader_in_middle_then_overrun() {
  NullLock lock;
  FrameRing ring(lock);
  ring.begin(s_slots, CAP);
  FrameRingReader r;
  r.attach(ring);

  pushN(ring, 0, 4);
  Frame f;
  TEST_ASSERT_TRUE(r.next(f));  // read frame 0, cursor = 1
  pushN(ring, 4, 20);           // head = 24, oldest = 16
  uint64_t first = 0;
  TEST_ASSERT_EQUAL_size_t(CAP, readAll(r, &first));
  TEST_ASSERT_EQUAL_UINT64(16, first);
  TEST_ASSERT_EQUAL_UINT64(15, r.lost());  // frames 1..15
}

static void test_written_and_wrap_many_times() {
  NullLock lock;
  FrameRing ring(lock);
  ring.begin(s_slots, CAP);
  FrameRingReader r;
  r.attach(ring);
  size_t total = 0;
  for (uint64_t i = 0; i < 1000; i += 5) {
    pushN(ring, i, 5);
    total += readAll(r);
  }
  TEST_ASSERT_EQUAL_UINT64(1000, ring.written());
  TEST_ASSERT_EQUAL_size_t(1000, total);
  TEST_ASSERT_EQUAL_UINT64(0, r.lost());
}

static void test_no_begin_or_attach_is_safe() {
  NullLock lock;
  FrameRing ring(lock);
  pushN(ring, 0, 3);  // no slots: frames are dropped
  TEST_ASSERT_EQUAL_UINT64(0, ring.written());

  FrameRingReader detached;
  Frame f;
  TEST_ASSERT_FALSE(detached.next(f));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_reader_gets_frames_in_order);
  RUN_TEST(test_new_reader_starts_at_end);
  RUN_TEST(test_readers_are_independent);
  RUN_TEST(test_slow_reader_loses_oldest);
  RUN_TEST(test_reader_in_middle_then_overrun);
  RUN_TEST(test_written_and_wrap_many_times);
  RUN_TEST(test_no_begin_or_attach_is_safe);
  return UNITY_END();
}
