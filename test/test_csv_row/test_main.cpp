// Host tests for msg_meta and csv_row: pio test -e native -f test_csv_row

#include <float.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "csv_row.h"
#include "msg_meta.h"

namespace {

char s_buf[CSV_ROW_MAX];

Frame attitudeFrame() {
  Frame f{};
  f.t_us = 42;
  mavlink_msg_attitude_pack(1, 1, &f.msg, 12345, 0.1f, -0.2f, 1.5f, 0.01f, 0.02f, 0.03f);
  return f;
}

const mavlink_message_info_t& find(uint32_t msgid) {
  const mavlink_message_info_t* info = msgMetaFind(msgid);
  TEST_ASSERT_NOT_NULL(info);
  return *info;
}

// Fill each field with the value that gives the longest text.
void fillWorstCase(Frame& f, const mavlink_message_info_t& info) {
  char* p = _MAV_PAYLOAD_NON_CONST(&f.msg);
  for (unsigned i = 0; i < info.num_fields; ++i) {
    const mavlink_field_info_t& fi = info.fields[i];
    const unsigned n = fi.array_length == 0 ? 1 : fi.array_length;
    for (unsigned k = 0; k < n; ++k) {
      switch (fi.type) {
        case MAVLINK_TYPE_CHAR: p[fi.wire_offset + k] = '"'; break;
        case MAVLINK_TYPE_UINT8_T: p[fi.wire_offset + k] = char(0xFF); break;
        case MAVLINK_TYPE_INT8_T: p[fi.wire_offset + k] = char(0x80); break;
        case MAVLINK_TYPE_UINT16_T: { const uint16_t v = 0xFFFF; memcpy(p + fi.wire_offset + 2 * k, &v, 2); } break;
        case MAVLINK_TYPE_INT16_T: { const int16_t v = INT16_MIN; memcpy(p + fi.wire_offset + 2 * k, &v, 2); } break;
        case MAVLINK_TYPE_UINT32_T: { const uint32_t v = UINT32_MAX; memcpy(p + fi.wire_offset + 4 * k, &v, 4); } break;
        case MAVLINK_TYPE_INT32_T: { const int32_t v = INT32_MIN; memcpy(p + fi.wire_offset + 4 * k, &v, 4); } break;
        case MAVLINK_TYPE_FLOAT: { const float v = -1.2345678e-38f; memcpy(p + fi.wire_offset + 4 * k, &v, 4); } break;
        case MAVLINK_TYPE_UINT64_T: { const uint64_t v = UINT64_MAX; memcpy(p + fi.wire_offset + 8 * k, &v, 8); } break;
        case MAVLINK_TYPE_INT64_T: { const int64_t v = INT64_MIN; memcpy(p + fi.wire_offset + 8 * k, &v, 8); } break;
        case MAVLINK_TYPE_DOUBLE: { const double v = -1.234567890123456e-308; memcpy(p + fi.wire_offset + 8 * k, &v, 8); } break;
      }
    }
  }
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_meta_find() {
  TEST_ASSERT_EQUAL_STRING("ATTITUDE", find(MAVLINK_MSG_ID_ATTITUDE).name);
  TEST_ASSERT_EQUAL_STRING("EKF_STATUS_REPORT", find(MAVLINK_MSG_ID_EKF_STATUS_REPORT).name);  // ardupilotmega
  TEST_ASSERT_NULL(msgMetaFind(0xFFFF00));
}

static void test_meta_table_is_sorted_and_complete() {
  TEST_ASSERT_GREATER_THAN(200, msgMetaCount());
  for (size_t i = 0; i < msgMetaCount(); ++i) {
    const mavlink_message_info_t& info = msgMetaAt(i);
    if (i > 0) TEST_ASSERT_TRUE(msgMetaAt(i - 1).msgid < info.msgid);
    TEST_ASSERT_EQUAL_PTR(&info, msgMetaFind(info.msgid));
    // The parser and the metadata use the same dialect.
    TEST_ASSERT_NOT_NULL(mavlink_get_msg_entry(info.msgid));
  }
}

static void test_attitude_header() {
  csvHeader(find(MAVLINK_MSG_ID_ATTITUDE), s_buf, sizeof(s_buf));
  TEST_ASSERT_EQUAL_STRING("t_us,sys,comp,time_boot_ms,roll,pitch,yaw,rollspeed,pitchspeed,yawspeed\n", s_buf);
}

static void test_attitude_row() {
  const Frame f = attitudeFrame();
  const size_t len = csvRow(f, find(MAVLINK_MSG_ID_ATTITUDE), s_buf, sizeof(s_buf));
  TEST_ASSERT_EQUAL_STRING("42,1,1,12345,0.1,-0.2,1.5,0.01,0.02,0.03\n", s_buf);
  TEST_ASSERT_EQUAL_size_t(strlen(s_buf), len);
}

static void test_array_columns() {
  const mavlink_message_info_t& info = find(MAVLINK_MSG_ID_BATTERY_STATUS);
  csvHeader(info, s_buf, sizeof(s_buf));
  TEST_ASSERT_NOT_NULL(strstr(s_buf, ",voltages_0,voltages_1,"));
  TEST_ASSERT_NOT_NULL(strstr(s_buf, ",voltages_9,"));

  uint16_t voltages[10] = {4200, 4100, 0, 0, 0, 0, 0, 0, 0, 65535};
  uint16_t ext[4] = {0, 0, 0, 0};
  Frame f{};
  f.t_us = 7;
  mavlink_msg_battery_status_pack(1, 1, &f.msg, 0, 0, 0, 2500, voltages, -100, 1000, 500, 80, 0, 0, ext, 0, 0);
  csvRow(f, info, s_buf, sizeof(s_buf));
  TEST_ASSERT_NOT_NULL(strstr(s_buf, ",4200,4100,0,0,0,0,0,0,0,65535,"));
}

static void test_long_byte_array_is_hex() {
  const mavlink_message_info_t& info = find(MAVLINK_MSG_ID_LOG_DATA);
  csvHeader(info, s_buf, sizeof(s_buf));
  TEST_ASSERT_EQUAL_STRING("t_us,sys,comp,id,ofs,count,data\n", s_buf);

  uint8_t data[MAVLINK_MSG_LOG_DATA_FIELD_DATA_LEN] = {0x0A, 0x1B, 0xFF};
  Frame f{};
  f.t_us = 5;
  mavlink_msg_log_data_pack(1, 1, &f.msg, 3, 1000, 3, data);  // id, ofs, count
  csvRow(f, info, s_buf, sizeof(s_buf));
  char expected[300] = "5,1,1,3,1000,3,0a1bff";
  for (size_t i = 3; i < sizeof(data); ++i) strcat(expected, "00");
  strcat(expected, "\n");
  TEST_ASSERT_EQUAL_STRING(expected, s_buf);
}

static void test_short_byte_array_is_columns() {
  csvHeader(find(MAVLINK_MSG_ID_ESC_TELEMETRY_1_TO_4), s_buf, sizeof(s_buf));
  TEST_ASSERT_NOT_NULL(strstr(s_buf, ",temperature_0,temperature_1,temperature_2,temperature_3,"));
}

static void test_text_is_quoted_and_escaped() {
  const mavlink_message_info_t& info = find(MAVLINK_MSG_ID_STATUSTEXT);
  csvHeader(info, s_buf, sizeof(s_buf));
  TEST_ASSERT_EQUAL_STRING("t_us,sys,comp,severity,text,id,chunk_seq\n", s_buf);

  Frame f{};
  f.t_us = 1;
  char text[50] = "Arm \"ok\",\nnext";  // pack copies 50 bytes
  mavlink_msg_statustext_pack(1, 1, &f.msg, 6, text, 0, 0);
  csvRow(f, info, s_buf, sizeof(s_buf));
  TEST_ASSERT_EQUAL_STRING("1,1,1,6,\"Arm \"\"ok\"\",?next\",0,0\n", s_buf);
}

static void test_text_full_length_has_no_nul() {
  Frame f{};
  char text[51];
  memset(text, 'a', 50);
  text[50] = '\0';
  mavlink_msg_statustext_pack(1, 1, &f.msg, 6, text, 0, 0);  // copies 50 chars, no '\0' in the payload
  csvRow(f, find(MAVLINK_MSG_ID_STATUSTEXT), s_buf, sizeof(s_buf));
  char expected[80];
  snprintf(expected, sizeof(expected), "0,1,1,6,\"%s\",0,0\n", text);
  TEST_ASSERT_EQUAL_STRING(expected, s_buf);
}

static void test_small_buffer_gives_no_part_of_line() {
  const Frame f = attitudeFrame();
  char small[20];
  memset(small, 'x', sizeof(small));
  TEST_ASSERT_EQUAL_size_t(0, csvRow(f, find(MAVLINK_MSG_ID_ATTITUDE), small, sizeof(small)));
  TEST_ASSERT_EQUAL_STRING("", small);
  TEST_ASSERT_EQUAL_size_t(0, csvHeader(find(MAVLINK_MSG_ID_ATTITUDE), small, sizeof(small)));
}

// Each message: the header and the worst-case row fit in CSV_ROW_MAX, and the row is not longer
// than csvRowMaxLen().
static void test_all_messages_fit_in_row_max() {
  size_t maxRow = 0;
  size_t maxHeader = 0;
  const char* maxName = "";
  for (size_t i = 0; i < msgMetaCount(); ++i) {
    const mavlink_message_info_t& info = msgMetaAt(i);
    const size_t h = csvHeader(info, s_buf, sizeof(s_buf));
    TEST_ASSERT_TRUE_MESSAGE(h > 0, info.name);
    if (h > maxHeader) maxHeader = h;

    const size_t limit = csvRowMaxLen(info);
    TEST_ASSERT_TRUE_MESSAGE(limit < CSV_ROW_MAX, info.name);
    if (limit > maxRow) {
      maxRow = limit;
      maxName = info.name;
    }

    Frame f{};
    f.t_us = UINT64_MAX;
    f.msg.msgid = info.msgid;
    f.msg.len = MAVLINK_MAX_PAYLOAD_LEN;
    f.msg.sysid = 255;
    f.msg.compid = 255;
    fillWorstCase(f, info);
    const size_t len = csvRow(f, info, s_buf, sizeof(s_buf));
    TEST_ASSERT_TRUE_MESSAGE(len > 0, info.name);
    TEST_ASSERT_TRUE_MESSAGE(len <= limit, info.name);
  }
  char msg[120];
  snprintf(msg, sizeof(msg), "messages %zu, max row %zu (%s), max header %zu", msgMetaCount(), maxRow, maxName, maxHeader);
  TEST_MESSAGE(msg);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_meta_find);
  RUN_TEST(test_meta_table_is_sorted_and_complete);
  RUN_TEST(test_attitude_header);
  RUN_TEST(test_attitude_row);
  RUN_TEST(test_array_columns);
  RUN_TEST(test_long_byte_array_is_hex);
  RUN_TEST(test_short_byte_array_is_columns);
  RUN_TEST(test_text_is_quoted_and_escaped);
  RUN_TEST(test_text_full_length_has_no_nul);
  RUN_TEST(test_small_buffer_gives_no_part_of_line);
  RUN_TEST(test_all_messages_fit_in_row_max);
  return UNITY_END();
}
