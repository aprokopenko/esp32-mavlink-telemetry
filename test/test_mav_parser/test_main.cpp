// Host tests for MavParser: pio test -e native -f test_mav_parser

#include <string.h>
#include <unity.h>

#include "mav_parser.h"

namespace {

// Channels for packing only. The parser under test does not use the MAVLink channels.
constexpr uint8_t CHAN_V2 = MAVLINK_COMM_1;
constexpr uint8_t CHAN_V1 = MAVLINK_COMM_2;

struct Packet {
  uint8_t buf[MAVLINK_MAX_PACKET_LEN];
  uint16_t len;
};

Packet attitude(uint8_t sysid, uint8_t compid, uint8_t chan = CHAN_V2) {
  mavlink_message_t msg;
  mavlink_msg_attitude_pack_chan(sysid, compid, chan, &msg, 12345, 0.1f, -0.2f, 1.5f, 0.01f, 0.02f, 0.03f);
  Packet p;
  p.len = mavlink_msg_to_send_buffer(p.buf, &msg);
  return p;
}

// Returns the number of frames that push() gave.
int feed(MavParser& parser, const Packet& p, mavlink_message_t* last = nullptr) {
  int n = 0;
  mavlink_message_t out;
  for (uint16_t i = 0; i < p.len; ++i) {
    if (parser.push(p.buf[i], out)) {
      ++n;
      if (last != nullptr) *last = out;
    }
  }
  return n;
}

}  // namespace

void setUp() {
  mavlink_reset_channel_status(CHAN_V2);
  mavlink_reset_channel_status(CHAN_V1);
  mavlink_get_channel_status(CHAN_V1)->flags |= MAVLINK_STATUS_FLAG_OUT_MAVLINK1;
}
void tearDown() {}

static void test_v2_frame_is_returned() {
  MavParser parser;
  mavlink_message_t msg;
  const Packet p = attitude(1, 1);

  TEST_ASSERT_EQUAL_INT(1, feed(parser, p, &msg));
  TEST_ASSERT_EQUAL_UINT32(MAVLINK_MSG_ID_ATTITUDE, msg.msgid);
  TEST_ASSERT_EQUAL_UINT8(MAVLINK_STX, msg.magic);

  mavlink_attitude_t att;
  mavlink_msg_attitude_decode(&msg, &att);
  TEST_ASSERT_EQUAL_UINT32(12345, att.time_boot_ms);
  TEST_ASSERT_EQUAL_FLOAT(1.5f, att.yaw);

  const ParserStats& s = parser.stats();
  TEST_ASSERT_EQUAL_UINT32(p.len, s.bytes);
  TEST_ASSERT_EQUAL_UINT32(1, s.frames);
  TEST_ASSERT_EQUAL_UINT32(0, s.crc_errors);
  TEST_ASSERT_EQUAL_UINT32(0, s.seq_lost);
}

static void test_v1_frame_is_counted_not_returned() {
  MavParser parser;
  const Packet p = attitude(1, 1, CHAN_V1);
  TEST_ASSERT_EQUAL_UINT8(MAVLINK_STX_MAVLINK1, p.buf[0]);

  TEST_ASSERT_EQUAL_INT(0, feed(parser, p));
  TEST_ASSERT_EQUAL_UINT32(1, parser.stats().v1_ignored);
  TEST_ASSERT_EQUAL_UINT32(0, parser.stats().frames);
}

static void test_bad_crc_then_recovery() {
  MavParser parser;
  Packet bad = attitude(1, 1);
  bad.buf[12] ^= 0xFF;  // payload byte

  TEST_ASSERT_EQUAL_INT(0, feed(parser, bad));
  TEST_ASSERT_EQUAL_UINT32(1, parser.stats().crc_errors);

  TEST_ASSERT_EQUAL_INT(1, feed(parser, attitude(1, 1)));
}

static void test_garbage_between_frames() {
  MavParser parser;
  Packet junk;
  junk.len = 40;
  for (uint16_t i = 0; i < junk.len; ++i) junk.buf[i] = uint8_t(i * 7);  // no STX bytes (0xFD, 0xFE)

  TEST_ASSERT_EQUAL_INT(1, feed(parser, attitude(1, 1)));
  TEST_ASSERT_EQUAL_INT(0, feed(parser, junk));
  TEST_ASSERT_EQUAL_INT(1, feed(parser, attitude(1, 1)));
  TEST_ASSERT_EQUAL_UINT32(0, parser.stats().seq_lost);
}

static void test_unknown_msgid_is_counted() {
  MavParser parser;
  mavlink_message_t msg{};
  msg.msgid = 0xFFFF00;  // 24-bit msgid, not in the dialect
  const char payload[] = "0123456789";
  memcpy(_MAV_PAYLOAD_NON_CONST(&msg), payload, sizeof(payload));
  mavlink_finalize_message_chan(&msg, 1, 1, CHAN_V2, sizeof(payload), sizeof(payload), 42);
  Packet p;
  p.len = mavlink_msg_to_send_buffer(p.buf, &msg);

  TEST_ASSERT_EQUAL_INT(0, feed(parser, p));
  TEST_ASSERT_EQUAL_UINT32(1, parser.stats().unknown_msgid);
  TEST_ASSERT_EQUAL_UINT32(0, parser.stats().crc_errors);
}

static void test_seq_gap_is_lost() {
  MavParser parser;
  const Packet p0 = attitude(1, 1);
  const Packet p1 = attitude(1, 1);
  attitude(1, 1);  // seq 2: lost on the line
  attitude(1, 1);  // seq 3: lost on the line
  const Packet p4 = attitude(1, 1);

  feed(parser, p0);
  feed(parser, p1);
  feed(parser, p4);
  TEST_ASSERT_EQUAL_UINT32(3, parser.stats().frames);
  TEST_ASSERT_EQUAL_UINT32(2, parser.stats().seq_lost);
}

static void test_seq_wrap_is_not_a_gap() {
  MavParser parser;
  mavlink_get_channel_status(CHAN_V2)->current_tx_seq = 254;
  feed(parser, attitude(1, 1));  // 254
  feed(parser, attitude(1, 1));  // 255
  feed(parser, attitude(1, 1));  // 0
  feed(parser, attitude(1, 1));  // 1
  TEST_ASSERT_EQUAL_UINT32(4, parser.stats().frames);
  TEST_ASSERT_EQUAL_UINT32(0, parser.stats().seq_lost);
}

static void test_seq_is_checked_per_source() {
  MavParser parser;
  // Same channel = one seq counter for both. Each source sees a gap of 1 frame, but nothing is lost
  // on the line. So the test uses two channels: one seq counter for each source.
  feed(parser, attitude(1, 1, MAVLINK_COMM_1));
  feed(parser, attitude(1, 191, MAVLINK_COMM_3));
  feed(parser, attitude(1, 1, MAVLINK_COMM_1));
  feed(parser, attitude(1, 191, MAVLINK_COMM_3));
  TEST_ASSERT_EQUAL_UINT32(4, parser.stats().frames);
  TEST_ASSERT_EQUAL_UINT32(0, parser.stats().seq_lost);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_v2_frame_is_returned);
  RUN_TEST(test_v1_frame_is_counted_not_returned);
  RUN_TEST(test_bad_crc_then_recovery);
  RUN_TEST(test_garbage_between_frames);
  RUN_TEST(test_unknown_msgid_is_counted);
  RUN_TEST(test_seq_gap_is_lost);
  RUN_TEST(test_seq_wrap_is_not_a_gap);
  RUN_TEST(test_seq_is_checked_per_source);
  return UNITY_END();
}
