// Host tests for lib/mavlink_logs: pio test -e native
// Now: a smoke test that the MAVLink library builds on the PC and a frame goes through pack -> parse.

#include <string.h>
#include <unity.h>

#include "frame.h"

void setUp() {}
void tearDown() {}

static void test_attitude_pack_parse_roundtrip() {
  mavlink_message_t tx;
  mavlink_msg_attitude_pack(1, 1, &tx, 12345, 0.1f, -0.2f, 1.5f, 0.01f, 0.02f, 0.03f);

  uint8_t buf[MAVLINK_MAX_PACKET_LEN];
  const uint16_t len = mavlink_msg_to_send_buffer(buf, &tx);

  mavlink_message_t rx;
  mavlink_status_t status;
  memset(&status, 0, sizeof(status));
  uint8_t got = 0;
  for (uint16_t i = 0; i < len; ++i) {
    got = mavlink_parse_char(MAVLINK_COMM_0, buf[i], &rx, &status);
  }
  TEST_ASSERT_EQUAL_UINT8(MAVLINK_FRAMING_OK, got);
  TEST_ASSERT_EQUAL_UINT8(MAVLINK_STX, rx.magic);  // MAVLink 2
  TEST_ASSERT_EQUAL_UINT32(MAVLINK_MSG_ID_ATTITUDE, rx.msgid);

  Frame f{42, rx};
  mavlink_attitude_t att;
  mavlink_msg_attitude_decode(&f.msg, &att);
  TEST_ASSERT_EQUAL_UINT32(12345, att.time_boot_ms);
  TEST_ASSERT_EQUAL_FLOAT(-0.2f, att.pitch);
  TEST_ASSERT_EQUAL_FLOAT(1.5f, att.yaw);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_attitude_pack_parse_roundtrip);
  return UNITY_END();
}
