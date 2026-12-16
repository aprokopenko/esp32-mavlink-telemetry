// Host tests for log_paths and session_meta: pio test -e native -f test_session_meta
// Also writes .pio/test_session_meta.ini: check it with Python configparser.

#include <stdio.h>
#include <string.h>
#include <unity.h>

#include <string>

#include "log_paths.h"
#include "mav.h"
#include "session_meta.h"

namespace {

bool appendToString(void* ctx, const char* data, size_t len) {
  static_cast<std::string*>(ctx)->append(data, len);
  return true;
}

// Fails after limit calls.
struct FailingWriter {
  int calls = 0;
  int limit = 0;
};
bool failAfter(void* ctx, const char*, size_t) {
  FailingWriter* w = static_cast<FailingWriter*>(ctx);
  return ++w->calls <= w->limit;
}

const uint32_t HZ_10[] = {MAVLINK_MSG_ID_ATTITUDE};
const uint32_t HZ_2[] = {MAVLINK_MSG_ID_SYS_STATUS};
const StreamRateGroup GROUPS[] = {{10.0f, HZ_10, 1}, {0.5f, HZ_2, 1}};
const ConstStreamRates RATES(GROUPS, 2);
const uint64_t PARTS[] = {1234567, 181234567};

SessionMeta exampleMeta() {
  SessionMeta m{};
  m.session = 7;
  m.boot = 12;
  m.build = "Dec 16 2026 12:00:00";
  m.startUs = 1234567;
  m.endUs = 181234567;
  m.partKb = 1024;
  m.quotaPct = 90;
  m.maxHzDefault = 5.0f;
  m.rates = &RATES;
  m.partStartUs = PARTS;
  m.partCount = 2;
  return m;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_paths() {
  char buf[LOG_PATH_MAX];
  TEST_ASSERT_EQUAL_size_t(6, logSessionDir(buf, sizeof(buf), 7));
  TEST_ASSERT_EQUAL_STRING("/S0007", buf);
  logSessionDir(buf, sizeof(buf), 123456);
  TEST_ASSERT_EQUAL_STRING("/S123456", buf);

  logSessionFile(buf, sizeof(buf), 7, LOG_META_FILE);
  TEST_ASSERT_EQUAL_STRING("/S0007/meta.txt", buf);

  logPartFile(buf, sizeof(buf), 7, "ATTITUDE", 1);
  TEST_ASSERT_EQUAL_STRING("/S0007/ATTITUDE.001.csv", buf);
  logPartFile(buf, sizeof(buf), 7, "ATTITUDE", 1234);
  TEST_ASSERT_EQUAL_STRING("/S0007/ATTITUDE.1234.csv", buf);
}

static void test_path_too_long() {
  char buf[10];
  TEST_ASSERT_EQUAL_size_t(0, logPartFile(buf, sizeof(buf), 7, "ATTITUDE", 1));
}

// The longest message name with the largest numbers fits LOG_PATH_MAX.
static void test_path_max_is_enough() {
  char buf[LOG_PATH_MAX];
  const char name[] = "COMPONENT_PREARM_STATUS_AND_SOME_MORE_XX";  // 40 chars
  TEST_ASSERT_TRUE(logPartFile(buf, sizeof(buf), 4294967295u, name, 99999) > 0);
}

static void test_parse_session_dir() {
  uint32_t s = 0;
  TEST_ASSERT_TRUE(logParseSessionDir("S0007", s));
  TEST_ASSERT_EQUAL_UINT32(7, s);
  TEST_ASSERT_TRUE(logParseSessionDir("S123456", s));
  TEST_ASSERT_EQUAL_UINT32(123456, s);
  TEST_ASSERT_FALSE(logParseSessionDir("S", s));
  TEST_ASSERT_FALSE(logParseSessionDir("S00a7", s));
  TEST_ASSERT_FALSE(logParseSessionDir("proto", s));
  TEST_ASSERT_FALSE(logParseSessionDir("S99999999999", s));  // more than uint32_t
}

static void test_parse_part_file() {
  uint32_t p = 0;
  TEST_ASSERT_TRUE(logParsePartFile("ATTITUDE.001.csv", p));
  TEST_ASSERT_EQUAL_UINT32(1, p);
  TEST_ASSERT_TRUE(logParsePartFile("GLOBAL_POSITION_INT.1234.csv", p));
  TEST_ASSERT_EQUAL_UINT32(1234, p);
  TEST_ASSERT_FALSE(logParsePartFile("meta.txt", p));
  TEST_ASSERT_FALSE(logParsePartFile("meta.tmp", p));
  TEST_ASSERT_FALSE(logParsePartFile("ATTITUDE.csv", p));
  TEST_ASSERT_FALSE(logParsePartFile(".001.csv", p));
  TEST_ASSERT_FALSE(logParsePartFile("ATTITUDE..csv", p));
  TEST_ASSERT_FALSE(logParsePartFile("ATTITUDE.0x1.csv", p));

  // Round trip with logPartFile (without the folder).
  char buf[LOG_PATH_MAX];
  logPartFile(buf, sizeof(buf), 7, "VFR_HUD", 42);
  TEST_ASSERT_TRUE(logParsePartFile(strrchr(buf, '/') + 1, p));
  TEST_ASSERT_EQUAL_UINT32(42, p);
}

static void test_meta_text() {
  std::string out;
  TEST_ASSERT_TRUE(sessionMetaWrite(exampleMeta(), appendToString, &out));
  const char* expected =
    "[session]\n"
    "number = 7\n"
    "boot = 12\n"
    "build = Dec 16 2026 12:00:00\n"
    "start_t_us = 1234567\n"
    "end_t_us = 181234567\n"
    "\n[settings]\n"
    "part_kb = 1024\n"
    "quota_pct = 90\n"
    "max_hz_default = 5\n"
    "\n[rates]\n"
    "ATTITUDE = 10\n"
    "SYS_STATUS = 0.5\n"
    "\n[parts]\n"
    "1 = 1234567\n"
    "2 = 181234567\n";
  TEST_ASSERT_EQUAL_STRING(expected, out.c_str());
}

static void test_meta_with_anchor() {
  SessionMeta m = exampleMeta();
  m.anchor.offer(TimeSource::FC, 1798000000000ULL, 2345678);
  std::string out;
  TEST_ASSERT_TRUE(sessionMetaWrite(m, appendToString, &out));
  TEST_ASSERT_NOT_NULL(strstr(out.c_str(), "\n[time_anchor]\nsource = fc\nutc_ms = 1798000000000\nt_us = 2345678\n"));

  // For the Python check.
  FILE* f = fopen(".pio/test_session_meta.ini", "wb");
  TEST_ASSERT_NOT_NULL(f);
  fwrite(out.data(), 1, out.size(), f);
  fclose(f);
}

static void test_meta_write_error_stops() {
  FailingWriter w;
  w.limit = 3;
  TEST_ASSERT_FALSE(sessionMetaWrite(exampleMeta(), failAfter, &w));
  TEST_ASSERT_EQUAL_INT(4, w.calls);  // no calls after the first error
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_paths);
  RUN_TEST(test_path_too_long);
  RUN_TEST(test_path_max_is_enough);
  RUN_TEST(test_parse_session_dir);
  RUN_TEST(test_parse_part_file);
  RUN_TEST(test_meta_text);
  RUN_TEST(test_meta_with_anchor);
  RUN_TEST(test_meta_write_error_stops);
  return UNITY_END();
}
