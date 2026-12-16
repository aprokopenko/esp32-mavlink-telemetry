// Host tests for MavEncoder: pio test -e native -f test_mav_encoder

#include <unity.h>

#include "mav_encoder.h"
#include "mav_parser.h"

namespace {

// Parses all bytes. Returns the number of frames; the last one goes to out.
int parse(const uint8_t* buf, size_t len, mavlink_message_t& out) {
  MavParser parser;
  int n = 0;
  mavlink_message_t msg;
  for (size_t i = 0; i < len; ++i) {
    if (parser.push(buf[i], msg)) {
      ++n;
      out = msg;
    }
  }
  return n;
}

mavlink_message_t heartbeat() {
  mavlink_heartbeat_t hb{};
  hb.type = MAV_TYPE_ONBOARD_CONTROLLER;
  hb.autopilot = MAV_AUTOPILOT_INVALID;
  hb.system_status = MAV_STATE_ACTIVE;
  hb.mavlink_version = 3;
  return mavMessage(MAVLINK_MSG_ID_HEARTBEAT, hb);
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_heartbeat_round_trip() {
  MavEncoder enc(254, 1);
  mavlink_message_t msg = heartbeat();
  uint8_t buf[MAVLINK_MAX_PACKET_LEN];
  const size_t len = enc.encode(msg, buf);
  TEST_ASSERT_GREATER_THAN(0, len);

  mavlink_message_t rx;
  TEST_ASSERT_EQUAL_INT(1, parse(buf, len, rx));
  TEST_ASSERT_EQUAL_UINT8(MAVLINK_STX, rx.magic);
  TEST_ASSERT_EQUAL_UINT32(MAVLINK_MSG_ID_HEARTBEAT, rx.msgid);
  TEST_ASSERT_EQUAL_UINT32(254, rx.sysid);
  TEST_ASSERT_EQUAL_UINT8(1, rx.compid);

  mavlink_heartbeat_t hb;
  mavlink_msg_heartbeat_decode(&rx, &hb);
  TEST_ASSERT_EQUAL_UINT8(MAV_TYPE_ONBOARD_CONTROLLER, hb.type);
  TEST_ASSERT_EQUAL_UINT8(MAV_AUTOPILOT_INVALID, hb.autopilot);
  TEST_ASSERT_EQUAL_UINT8(MAV_STATE_ACTIVE, hb.system_status);
  TEST_ASSERT_EQUAL_UINT8(3, hb.mavlink_version);
}

// The same bytes as the library pack function: the encoder is a drop-in for mavlink_msg_*_pack.
static void test_same_bytes_as_pack() {
  mavlink_status_t* st = mavlink_get_channel_status(MAVLINK_COMM_1);
  mavlink_reset_channel_status(MAVLINK_COMM_1);
  st->current_tx_seq = 0;
  mavlink_message_t ref;
  mavlink_msg_command_long_pack_chan(254, 1, MAVLINK_COMM_1, &ref, 1, 1, MAV_CMD_SET_MESSAGE_INTERVAL, 0,
                                     MAVLINK_MSG_ID_ATTITUDE, 100000, 0, 0, 0, 0, 0);
  uint8_t refBuf[MAVLINK_MAX_PACKET_LEN];
  const size_t refLen = mavlink_msg_to_send_buffer(refBuf, &ref);

  mavlink_command_long_t cmd{};
  cmd.target_system = 1;
  cmd.target_component = 1;
  cmd.command = MAV_CMD_SET_MESSAGE_INTERVAL;
  cmd.param1 = MAVLINK_MSG_ID_ATTITUDE;
  cmd.param2 = 100000;
  mavlink_message_t msg = mavMessage(MAVLINK_MSG_ID_COMMAND_LONG, cmd);
  MavEncoder enc(254, 1);
  uint8_t buf[MAVLINK_MAX_PACKET_LEN];
  const size_t len = enc.encode(msg, buf);

  TEST_ASSERT_EQUAL_size_t(refLen, len);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(refBuf, buf, len);
}

static void test_seq_increments() {
  MavEncoder enc(254, 1);
  uint8_t buf[MAVLINK_MAX_PACKET_LEN];
  for (int i = 0; i < 300; ++i) {
    mavlink_message_t msg = heartbeat();
    enc.encode(msg, buf);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(i), msg.seq);  // wraps at 256
  }
}

static void test_unknown_msgid_is_rejected() {
  MavEncoder enc(254, 1);
  mavlink_heartbeat_t hb{};
  mavlink_message_t msg = mavMessage(0xFFFFFF, hb);
  uint8_t buf[MAVLINK_MAX_PACKET_LEN];
  TEST_ASSERT_EQUAL_size_t(0, enc.encode(msg, buf));

  // seq is not used by the rejected message.
  mavlink_message_t ok = heartbeat();
  enc.encode(ok, buf);
  TEST_ASSERT_EQUAL_UINT8(0, ok.seq);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_heartbeat_round_trip);
  RUN_TEST(test_same_bytes_as_pack);
  RUN_TEST(test_seq_increments);
  RUN_TEST(test_unknown_msgid_is_rejected);
  return UNITY_END();
}
