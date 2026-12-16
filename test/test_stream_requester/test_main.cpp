// Host tests for StreamRequester and ConstStreamRates: pio test -e native -f test_stream_requester

#include <unity.h>

#include "stream_requester.h"

namespace {

constexpr uint8_t SELF_SYSID = 254;
constexpr uint8_t FC_SYSID = 1;
constexpr uint8_t FC_COMPID = 1;
constexpr uint32_t TIMEOUT_MS = 1000;
constexpr uint8_t ATTEMPTS = 3;

const uint32_t HZ_10[] = {MAVLINK_MSG_ID_ATTITUDE};
const uint32_t HZ_2[] = {MAVLINK_MSG_ID_SYS_STATUS, MAVLINK_MSG_ID_VIBRATION};
const StreamRateGroup GROUPS[] = {{10.0f, HZ_10, 1}, {2.0f, HZ_2, 2}};
const ConstStreamRates RATES(GROUPS, 2);

mavlink_command_long_t decodeCmd(const mavlink_message_t& msg) {
  TEST_ASSERT_EQUAL_UINT32(MAVLINK_MSG_ID_COMMAND_LONG, msg.msgid);
  mavlink_command_long_t cmd;
  mavlink_msg_command_long_decode(&msg, &cmd);
  return cmd;
}

mavlink_message_t ack(uint8_t result, uint16_t command = MAV_CMD_SET_MESSAGE_INTERVAL, uint8_t sysid = FC_SYSID,
                      uint8_t targetSys = SELF_SYSID) {
  mavlink_message_t msg;
  mavlink_msg_command_ack_pack_chan(sysid, FC_COMPID, MAVLINK_COMM_1, &msg, command, result, 0, 0, targetSys, 1);
  return msg;
}

// Answers each command with result. Returns the number of commands sent.
int runWithAcks(StreamRequester& rq, uint8_t result) {
  mavlink_message_t out;
  int sent = 0;
  for (uint32_t t = 0; t < 100 && rq.running(); ++t) {
    if (rq.poll(t, out)) {
      ++sent;
      rq.onFrame(ack(result));
    }
  }
  return sent;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_const_rates_flatten_groups() {
  TEST_ASSERT_EQUAL_size_t(3, RATES.count());
  TEST_ASSERT_EQUAL_UINT32(MAVLINK_MSG_ID_ATTITUDE, RATES.at(0).msgid);
  TEST_ASSERT_EQUAL_FLOAT(10.0f, RATES.at(0).hz);
  TEST_ASSERT_EQUAL_UINT32(MAVLINK_MSG_ID_VIBRATION, RATES.at(2).msgid);
  TEST_ASSERT_EQUAL_FLOAT(2.0f, RATES.at(2).hz);

  float hz = -1.0f;
  TEST_ASSERT_TRUE(findStreamRate(RATES, MAVLINK_MSG_ID_SYS_STATUS, hz));
  TEST_ASSERT_EQUAL_FLOAT(2.0f, hz);
  TEST_ASSERT_FALSE(findStreamRate(RATES, MAVLINK_MSG_ID_HEARTBEAT, hz));
  TEST_ASSERT_EQUAL_FLOAT(2.0f, hz);  // not changed
}

static void test_not_started_sends_nothing() {
  StreamRequester rq(RATES, SELF_SYSID, TIMEOUT_MS, ATTEMPTS);
  mavlink_message_t out;
  TEST_ASSERT_FALSE(rq.poll(0, out));
  TEST_ASSERT_FALSE(rq.running());
}

static void test_command_fields() {
  StreamRequester rq(RATES, SELF_SYSID, TIMEOUT_MS, ATTEMPTS);
  rq.start(FC_SYSID, FC_COMPID);
  mavlink_message_t out;
  TEST_ASSERT_TRUE(rq.poll(0, out));
  const mavlink_command_long_t cmd = decodeCmd(out);
  TEST_ASSERT_EQUAL_UINT8(FC_SYSID, cmd.target_system);
  TEST_ASSERT_EQUAL_UINT8(FC_COMPID, cmd.target_component);
  TEST_ASSERT_EQUAL_UINT16(MAV_CMD_SET_MESSAGE_INTERVAL, cmd.command);
  TEST_ASSERT_EQUAL_UINT8(0, cmd.confirmation);
  TEST_ASSERT_EQUAL_FLOAT(MAVLINK_MSG_ID_ATTITUDE, cmd.param1);
  TEST_ASSERT_EQUAL_FLOAT(100000.0f, cmd.param2);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, cmd.param7);
}

// One command in flight: the next one goes only after the ACK.
static void test_one_command_at_a_time() {
  StreamRequester rq(RATES, SELF_SYSID, TIMEOUT_MS, ATTEMPTS);
  rq.start(FC_SYSID, FC_COMPID);
  mavlink_message_t out;
  TEST_ASSERT_TRUE(rq.poll(0, out));
  TEST_ASSERT_FALSE(rq.poll(10, out));
  TEST_ASSERT_FALSE(rq.poll(500, out));
  rq.onFrame(ack(MAV_RESULT_ACCEPTED));
  TEST_ASSERT_TRUE(rq.poll(510, out));
  TEST_ASSERT_EQUAL_FLOAT(MAVLINK_MSG_ID_SYS_STATUS, decodeCmd(out).param1);
  TEST_ASSERT_EQUAL_FLOAT(500000.0f, decodeCmd(out).param2);
}

static void test_all_accepted() {
  StreamRequester rq(RATES, SELF_SYSID, TIMEOUT_MS, ATTEMPTS);
  rq.start(FC_SYSID, FC_COMPID);
  TEST_ASSERT_EQUAL_INT(3, runWithAcks(rq, MAV_RESULT_ACCEPTED));
  TEST_ASSERT_FALSE(rq.running());
  TEST_ASSERT_TRUE(rq.takeFinished());
  TEST_ASSERT_FALSE(rq.takeFinished());  // one time only
  const StreamRequester::Summary s = rq.summary();
  TEST_ASSERT_EQUAL_size_t(3, s.ok);
  TEST_ASSERT_EQUAL_size_t(0, s.rejected);
  TEST_ASSERT_EQUAL_size_t(0, s.noAck);
}

static void test_rejected() {
  StreamRequester rq(RATES, SELF_SYSID, TIMEOUT_MS, ATTEMPTS);
  rq.start(FC_SYSID, FC_COMPID);
  TEST_ASSERT_EQUAL_INT(3, runWithAcks(rq, MAV_RESULT_UNSUPPORTED));
  TEST_ASSERT_EQUAL_size_t(3, rq.summary().rejected);
  TEST_ASSERT_EQUAL(StreamRequester::State::REJECTED, rq.state(1));
  TEST_ASSERT_EQUAL_UINT8(MAV_RESULT_UNSUPPORTED, rq.result(1));
}

static void test_repeat_then_no_ack() {
  StreamRequester rq(RATES, SELF_SYSID, TIMEOUT_MS, ATTEMPTS);
  rq.start(FC_SYSID, FC_COMPID);
  mavlink_message_t out;
  TEST_ASSERT_TRUE(rq.poll(0, out));
  TEST_ASSERT_FALSE(rq.poll(TIMEOUT_MS - 1, out));
  TEST_ASSERT_TRUE(rq.poll(TIMEOUT_MS, out));  // repeat 1
  TEST_ASSERT_EQUAL_UINT8(1, decodeCmd(out).confirmation);
  TEST_ASSERT_TRUE(rq.poll(2 * TIMEOUT_MS, out));  // repeat 2
  TEST_ASSERT_EQUAL_UINT8(2, decodeCmd(out).confirmation);
  TEST_ASSERT_EQUAL_FLOAT(MAVLINK_MSG_ID_ATTITUDE, decodeCmd(out).param1);

  // Attempts are used: the next message goes at once.
  TEST_ASSERT_TRUE(rq.poll(3 * TIMEOUT_MS, out));
  TEST_ASSERT_EQUAL_FLOAT(MAVLINK_MSG_ID_SYS_STATUS, decodeCmd(out).param1);
  TEST_ASSERT_EQUAL_UINT8(0, decodeCmd(out).confirmation);
  TEST_ASSERT_EQUAL(StreamRequester::State::NO_ACK, rq.state(0));
}

// ACKs that are not for the current command do not move the run.
static void test_foreign_acks_are_ignored() {
  StreamRequester rq(RATES, SELF_SYSID, TIMEOUT_MS, ATTEMPTS);
  rq.start(FC_SYSID, FC_COMPID);
  mavlink_message_t out;
  TEST_ASSERT_TRUE(rq.poll(0, out));
  rq.onFrame(ack(MAV_RESULT_ACCEPTED, MAV_CMD_REQUEST_MESSAGE));                         // other command
  rq.onFrame(ack(MAV_RESULT_ACCEPTED, MAV_CMD_SET_MESSAGE_INTERVAL, 2));                 // other FC
  rq.onFrame(ack(MAV_RESULT_ACCEPTED, MAV_CMD_SET_MESSAGE_INTERVAL, FC_SYSID, 255));     // GCS command
  rq.onFrame(ack(MAV_RESULT_IN_PROGRESS));                                               // not final
  TEST_ASSERT_FALSE(rq.poll(10, out));
  TEST_ASSERT_EQUAL(StreamRequester::State::PENDING, rq.state(0));

  rq.onFrame(ack(MAV_RESULT_ACCEPTED, MAV_CMD_SET_MESSAGE_INTERVAL, FC_SYSID, 0));  // target not filled: ok
  TEST_ASSERT_EQUAL(StreamRequester::State::OK, rq.state(0));
}

static void test_stop_and_restart() {
  StreamRequester rq(RATES, SELF_SYSID, TIMEOUT_MS, ATTEMPTS);
  rq.start(FC_SYSID, FC_COMPID);
  mavlink_message_t out;
  rq.poll(0, out);
  rq.onFrame(ack(MAV_RESULT_ACCEPTED));
  rq.stop();
  TEST_ASSERT_FALSE(rq.poll(10, out));
  TEST_ASSERT_FALSE(rq.takeFinished());

  // After a link up: again from the first message.
  rq.start(FC_SYSID, FC_COMPID);
  TEST_ASSERT_EQUAL(StreamRequester::State::PENDING, rq.state(0));
  TEST_ASSERT_TRUE(rq.poll(20, out));
  TEST_ASSERT_EQUAL_FLOAT(MAVLINK_MSG_ID_ATTITUDE, decodeCmd(out).param1);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_const_rates_flatten_groups);
  RUN_TEST(test_not_started_sends_nothing);
  RUN_TEST(test_command_fields);
  RUN_TEST(test_one_command_at_a_time);
  RUN_TEST(test_all_accepted);
  RUN_TEST(test_rejected);
  RUN_TEST(test_repeat_then_no_ack);
  RUN_TEST(test_foreign_acks_are_ignored);
  RUN_TEST(test_stop_and_restart);
  return UNITY_END();
}
