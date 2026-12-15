// Host tests for TimeAnchor: pio test -e native -f test_time_anchor

#include <unity.h>

#include "time_anchor.h"

namespace {

constexpr uint64_t UTC = 1765800000000ULL;  // 2025-12-15 12:00:00 UTC

}  // namespace

void setUp() {}
void tearDown() {}

static void test_no_anchor() {
  TimeAnchor a;
  TEST_ASSERT_FALSE(a.valid());
  TEST_ASSERT_EQUAL_UINT8(uint8_t(TimeSource::NONE), uint8_t(a.source()));
  TEST_ASSERT_EQUAL_UINT64(0, a.toUtcMs(123456));
}

static void test_browser_sets_anchor_once() {
  TimeAnchor a;
  TEST_ASSERT_TRUE(a.offer(TimeSource::BROWSER, UTC, 5000000));
  TEST_ASSERT_TRUE(a.valid());
  TEST_ASSERT_FALSE(a.offer(TimeSource::BROWSER, UTC + 99999, 6000000));  // second page open: no change
  TEST_ASSERT_EQUAL_UINT64(UTC, a.utcMs());
  TEST_ASSERT_EQUAL_UINT64(5000000, a.tUs());
}

static void test_fc_replaces_browser_and_not_back() {
  TimeAnchor a;
  a.offer(TimeSource::BROWSER, UTC, 5000000);
  TEST_ASSERT_TRUE(a.offer(TimeSource::FC, UTC + 150, 5100000));
  TEST_ASSERT_EQUAL_UINT8(uint8_t(TimeSource::FC), uint8_t(a.source()));
  TEST_ASSERT_FALSE(a.offer(TimeSource::BROWSER, UTC + 500, 5200000));
  TEST_ASSERT_FALSE(a.offer(TimeSource::FC, UTC + 1000, 6100000));  // next SYSTEM_TIME: keep the first
  TEST_ASSERT_EQUAL_UINT64(UTC + 150, a.utcMs());
}

static void test_invalid_time_is_ignored() {
  TimeAnchor a;
  TEST_ASSERT_FALSE(a.offer(TimeSource::FC, 0, 1000));                // no GPS: time_unix_usec = 0
  TEST_ASSERT_FALSE(a.offer(TimeSource::FC, 315964800000ULL, 1000));  // 1980: GPS epoch, no fix
  TEST_ASSERT_FALSE(a.offer(TimeSource::NONE, UTC, 1000));
  TEST_ASSERT_FALSE(a.valid());
  TEST_ASSERT_TRUE(a.offer(TimeSource::FC, TIME_ANCHOR_MIN_UTC_MS, 1000));
}

static void test_to_utc_after_and_before_anchor() {
  TimeAnchor a;
  a.offer(TimeSource::FC, UTC, 60000000);                       // t_us = 60 s
  TEST_ASSERT_EQUAL_UINT64(UTC + 2500, a.toUtcMs(62500000));    // 2.5 s later
  TEST_ASSERT_EQUAL_UINT64(UTC - 60000, a.toUtcMs(0));          // session start, 60 s before
  TEST_ASSERT_EQUAL_UINT64(UTC + 3600000, a.toUtcMs(3660000000ULL));  // 1 h later
}

static void test_source_names() {
  TEST_ASSERT_EQUAL_STRING("none", timeSourceName(TimeSource::NONE));
  TEST_ASSERT_EQUAL_STRING("browser", timeSourceName(TimeSource::BROWSER));
  TEST_ASSERT_EQUAL_STRING("fc", timeSourceName(TimeSource::FC));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_no_anchor);
  RUN_TEST(test_browser_sets_anchor_once);
  RUN_TEST(test_fc_replaces_browser_and_not_back);
  RUN_TEST(test_invalid_time_is_ignored);
  RUN_TEST(test_to_utc_after_and_before_anchor);
  RUN_TEST(test_source_names);
  return UNITY_END();
}
