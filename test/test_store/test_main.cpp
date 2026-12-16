// Host tests for TelemetryStore and RateLimiter: pio test -e native -f test_store

#include <string.h>
#include <unity.h>

#include "rate_limiter.h"
#include "telemetry_store.h"

namespace {

constexpr uint64_t SEC = 1000000;

// Counts the calls: lock and unlock must be in pairs.
class CountingLock : public Lock {
public:
  void lock() override {
    TEST_ASSERT_EQUAL_INT(0, depth);
    depth++;
    calls++;
  }
  void unlock() override { depth--; }
  int depth = 0;
  int calls = 0;
};

// pack() removes the zero bytes at the end of the payload and writes the CRC there. The parser fills
// them with zeros again: do the same, so the frame is as the receiver sees it.
Frame& asReceived(Frame& f) {
  memset(_MAV_PAYLOAD_NON_CONST(&f.msg) + f.msg.len, 0, MAVLINK_MAX_PAYLOAD_LEN - f.msg.len);
  return f;
}

Frame attitude(uint8_t sysid, uint8_t compid, uint64_t t_us, uint32_t time_boot_ms = 0) {
  Frame f{};
  f.t_us = t_us;
  mavlink_msg_attitude_pack(sysid, compid, &f.msg, time_boot_ms, 0, 0, 0, 0, 0, 0);
  return asReceived(f);
}

Frame heartbeat(uint8_t sysid, uint8_t compid, uint64_t t_us) {
  Frame f{};
  f.t_us = t_us;
  mavlink_msg_heartbeat_pack(sysid, compid, &f.msg, 2, 3, 81, 0, 3);
  return asReceived(f);
}

TelemetryStore::Slot s_slots[8];

}  // namespace

void setUp() {}
void tearDown() {}

// --- TelemetryStore ---------------------------------------------------------

static void test_store_counts_each_key() {
  CountingLock lock;
  TelemetryStore store(lock, 2000);
  store.begin(s_slots, 8);

  store.update(attitude(1, 1, 10));
  store.update(attitude(1, 1, 20));
  store.update(heartbeat(1, 1, 30));
  store.update(attitude(1, 191, 40));  // other component: other key

  MsgStats st[8];
  TEST_ASSERT_EQUAL_size_t(3, store.stats(st, 8));
  TEST_ASSERT_EQUAL_UINT32(MAVLINK_MSG_ID_ATTITUDE, st[0].msgid);
  TEST_ASSERT_EQUAL_UINT32(2, st[0].count);
  TEST_ASSERT_EQUAL_UINT64(20, st[0].last_t_us);
  TEST_ASSERT_EQUAL_UINT32(MAVLINK_MSG_ID_HEARTBEAT, st[1].msgid);
  TEST_ASSERT_EQUAL_UINT8(191, st[2].compid);
  TEST_ASSERT_EQUAL_UINT32(1, st[2].count);

  TEST_ASSERT_EQUAL_size_t(2, store.stats(st, 2));  // max is respected
  TEST_ASSERT_EQUAL_INT(0, lock.depth);
  TEST_ASSERT_TRUE(lock.calls > 0);
}

static void test_store_last_frame() {
  NullLock lock;
  TelemetryStore store(lock, 2000);
  store.begin(s_slots, 8);
  store.update(attitude(1, 1, 10, 111));
  store.update(attitude(1, 1, 20, 222));

  Frame f;
  TEST_ASSERT_TRUE(store.last(1, 1, MAVLINK_MSG_ID_ATTITUDE, f));
  TEST_ASSERT_EQUAL_UINT64(20, f.t_us);
  TEST_ASSERT_EQUAL_UINT32(222, mavlink_msg_attitude_get_time_boot_ms(&f.msg));
  TEST_ASSERT_FALSE(store.last(1, 1, MAVLINK_MSG_ID_HEARTBEAT, f));
  TEST_ASSERT_FALSE(store.last(2, 1, MAVLINK_MSG_ID_ATTITUDE, f));
}

static void test_store_hz() {
  NullLock lock;
  TelemetryStore store(lock, 2000);
  store.begin(s_slots, 8);

  store.update(attitude(1, 1, 0));  // before the first window: not in the rate
  store.tick(0);
  for (int i = 0; i < 20; ++i) {
    const uint64_t t = uint64_t(i) * 100000;  // 10 Hz
    store.update(attitude(1, 1, t));
    store.tick(t);
  }
  MsgStats st;
  store.stats(&st, 1);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, st.hz);  // the window is not full yet

  store.tick(2 * SEC);
  store.stats(&st, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, st.hz);
  TEST_ASSERT_EQUAL_UINT32(21, st.count);

  // No frames in the next window: the stream stopped.
  store.tick(4 * SEC);
  store.stats(&st, 1);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, st.hz);
}

static void test_store_overflow() {
  NullLock lock;
  TelemetryStore store(lock, 2000);
  store.begin(s_slots, 2);
  store.update(attitude(1, 1, 1));
  store.update(heartbeat(1, 1, 2));
  store.update(attitude(1, 2, 3));  // third key: no slot
  store.update(attitude(1, 1, 4));  // known key: still counted

  TEST_ASSERT_EQUAL_size_t(2, store.size());
  TEST_ASSERT_EQUAL_UINT32(1, store.overflow());
  MsgStats st[2];
  store.stats(st, 2);
  TEST_ASSERT_EQUAL_UINT32(2, st[0].count);
}

static void test_store_without_begin_is_safe() {
  NullLock lock;
  TelemetryStore store(lock, 2000);
  store.update(attitude(1, 1, 1));
  store.tick(5 * SEC);
  TEST_ASSERT_EQUAL_size_t(0, store.size());
  TEST_ASSERT_EQUAL_UINT32(1, store.overflow());
}

// --- RateLimiter ------------------------------------------------------------

// Sends a stream at hz for the time [from_us, to_us) with optional jitter. Returns the accepted count.
int stream(RateLimiter& rl, uint32_t msgid, float hz, uint64_t from_us, uint64_t to_us, int64_t jitter_us = 0) {
  int accepted = 0;
  const uint64_t period = uint64_t(1e6f / hz);
  int i = 0;
  for (uint64_t t = from_us; t < to_us; t += period, ++i) {
    const int64_t j = (i % 2 == 0) ? jitter_us : -jitter_us;  // +j, -j, +j, ...
    if (rl.accept(1, 1, msgid, uint64_t(int64_t(t) + j))) accepted++;
  }
  return accepted;
}

static void test_limiter_decimates_to_max_hz() {
  RateLimiter rl(nullptr, 5.0f);
  const int n = stream(rl, MAVLINK_MSG_ID_ATTITUDE, 10.0f, 0, 10 * SEC);  // 100 frames
  TEST_ASSERT_INT_WITHIN(1, 50, n);
}

static void test_limiter_keeps_stream_at_limit_with_jitter() {
  RateLimiter rl(nullptr, 5.0f);
  const int n = stream(rl, MAVLINK_MSG_ID_ATTITUDE, 5.0f, 0, 10 * SEC, 10000);  // 50 frames, +-10 ms
  TEST_ASSERT_EQUAL_INT(50, n);
}

static void test_limiter_long_run_not_above_limit() {
  RateLimiter rl(nullptr, 5.0f);
  const int n = stream(rl, MAVLINK_MSG_ID_ATTITUDE, 6.0f, 0, 60 * SEC, 5000);  // 360 frames
  TEST_ASSERT_TRUE(n <= 5 * 60 + 1);
  TEST_ASSERT_TRUE(n >= 5 * 60 - 5);
}

static void test_limiter_no_burst_after_pause() {
  RateLimiter rl(nullptr, 5.0f);
  stream(rl, MAVLINK_MSG_ID_ATTITUDE, 10.0f, 0, 1 * SEC);
  const int n = stream(rl, MAVLINK_MSG_ID_ATTITUDE, 10.0f, 11 * SEC, 12 * SEC);  // after 10 s pause
  TEST_ASSERT_INT_WITHIN(1, 5, n);
}

static void test_limiter_rate_table() {
  const uint32_t hz20[] = {MAVLINK_MSG_ID_ATTITUDE};
  const uint32_t hz1[] = {MAVLINK_MSG_ID_HEARTBEAT};
  const StreamRateGroup groups[] = {{20.0f, hz20, 1}, {1.0f, hz1, 1}};
  const ConstStreamRates rates(groups, 2);
  RateLimiter rl(&rates, 5.0f);
  TEST_ASSERT_EQUAL_INT(100, stream(rl, MAVLINK_MSG_ID_ATTITUDE, 10.0f, 0, 10 * SEC));  // under the limit
  TEST_ASSERT_INT_WITHIN(1, 10, stream(rl, MAVLINK_MSG_ID_HEARTBEAT, 10.0f, 0, 10 * SEC));
  TEST_ASSERT_INT_WITHIN(1, 50, stream(rl, MAVLINK_MSG_ID_VFR_HUD, 10.0f, 0, 10 * SEC));  // default
}

static void test_limiter_default_zero_is_no_limit() {
  RateLimiter rl(nullptr, 0.0f);
  TEST_ASSERT_EQUAL_INT(100, stream(rl, MAVLINK_MSG_ID_ATTITUDE, 10.0f, 0, 10 * SEC));
}

static void test_limiter_keys_are_separate() {
  RateLimiter rl(nullptr, 1.0f);
  TEST_ASSERT_TRUE(rl.accept(1, 1, MAVLINK_MSG_ID_ATTITUDE, 0));
  TEST_ASSERT_TRUE(rl.accept(1, 2, MAVLINK_MSG_ID_ATTITUDE, 1000));  // other source
  TEST_ASSERT_TRUE(rl.accept(1, 1, MAVLINK_MSG_ID_HEARTBEAT, 2000));  // other msgid
  TEST_ASSERT_FALSE(rl.accept(1, 1, MAVLINK_MSG_ID_ATTITUDE, 3000));
}

static void test_limiter_overflow_keeps_frames() {
  RateLimiter rl(nullptr, 1.0f);
  for (uint32_t id = 0; id < RateLimiter::MAX_KEYS; ++id) rl.accept(1, 1, id, 0);
  TEST_ASSERT_TRUE(rl.accept(1, 1, 1000, 0));
  TEST_ASSERT_TRUE(rl.accept(1, 1, 1000, 1));  // not limited: no key
  TEST_ASSERT_EQUAL_UINT32(2, rl.overflow());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_store_counts_each_key);
  RUN_TEST(test_store_last_frame);
  RUN_TEST(test_store_hz);
  RUN_TEST(test_store_overflow);
  RUN_TEST(test_store_without_begin_is_safe);
  RUN_TEST(test_limiter_decimates_to_max_hz);
  RUN_TEST(test_limiter_keeps_stream_at_limit_with_jitter);
  RUN_TEST(test_limiter_long_run_not_above_limit);
  RUN_TEST(test_limiter_no_burst_after_pause);
  RUN_TEST(test_limiter_rate_table);
  RUN_TEST(test_limiter_default_zero_is_no_limit);
  RUN_TEST(test_limiter_keys_are_separate);
  RUN_TEST(test_limiter_overflow_keeps_frames);
  return UNITY_END();
}
