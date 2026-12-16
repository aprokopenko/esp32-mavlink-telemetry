// Host tests for FcStateMonitor: pio test -e native -f test_fc_state_monitor

#include <unity.h>

#include "fc_state_monitor.h"

namespace {

using Change = FcStateMonitor::Change;
constexpr uint32_t TIMEOUT_MS = 3000;

mavlink_message_t heartbeat(uint8_t sysid, uint8_t compid, uint8_t type = MAV_TYPE_QUADROTOR,
                            uint8_t autopilot = MAV_AUTOPILOT_ARDUPILOTMEGA) {
  mavlink_message_t msg;
  mavlink_msg_heartbeat_pack_chan(sysid, compid, MAVLINK_COMM_1, &msg, type, autopilot, 0, 0, MAV_STATE_STANDBY);
  return msg;
}

mavlink_message_t attitude(uint8_t sysid, uint8_t compid) {
  mavlink_message_t msg;
  mavlink_msg_attitude_pack_chan(sysid, compid, MAVLINK_COMM_1, &msg, 1, 0, 0, 0, 0, 0, 0);
  return msg;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_no_heartbeat_no_link() {
  FcStateMonitor m(TIMEOUT_MS);
  TEST_ASSERT_EQUAL(Change::NONE, m.poll(0));
  m.onFrame(attitude(1, 1), 10);
  TEST_ASSERT_EQUAL(Change::NONE, m.poll(10));
  TEST_ASSERT_FALSE(m.linkUp());
}

static void test_up_then_down_after_timeout() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(heartbeat(1, 1), 100);
  TEST_ASSERT_EQUAL(Change::LINK_UP, m.poll(100));
  TEST_ASSERT_TRUE(m.linkUp());
  TEST_ASSERT_EQUAL_UINT8(1, m.fcSysid());
  TEST_ASSERT_EQUAL_UINT8(1, m.fcCompid());
  TEST_ASSERT_EQUAL_UINT8(MAV_TYPE_QUADROTOR, m.fcType());
  TEST_ASSERT_EQUAL_UINT8(MAV_AUTOPILOT_ARDUPILOTMEGA, m.fcAutopilot());

  TEST_ASSERT_EQUAL(Change::NONE, m.poll(100 + TIMEOUT_MS - 1));
  TEST_ASSERT_EQUAL(Change::LINK_DOWN, m.poll(100 + TIMEOUT_MS));
  TEST_ASSERT_FALSE(m.linkUp());
  TEST_ASSERT_EQUAL(Change::NONE, m.poll(100 + 2 * TIMEOUT_MS));
}

static void test_heartbeats_keep_link_up() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(heartbeat(1, 1), 0);
  TEST_ASSERT_EQUAL(Change::LINK_UP, m.poll(0));
  for (uint32_t t = 1000; t <= 20000; t += 1000) {
    m.onFrame(heartbeat(1, 1), t);
    TEST_ASSERT_EQUAL(Change::NONE, m.poll(t + 500));
  }
}

static void test_up_again_after_down() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(heartbeat(1, 1), 0);
  m.poll(0);
  TEST_ASSERT_EQUAL(Change::LINK_DOWN, m.poll(TIMEOUT_MS));
  m.onFrame(heartbeat(1, 1), 10000);
  TEST_ASSERT_EQUAL(Change::LINK_UP, m.poll(10000));
}

// GCS, companion (autopilot INVALID) and the ESP itself are not the FC.
static void test_non_autopilot_heartbeats_are_ignored() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(heartbeat(255, 190, MAV_TYPE_GCS, MAV_AUTOPILOT_INVALID), 0);
  m.onFrame(heartbeat(255, 190, MAV_TYPE_GCS, MAV_AUTOPILOT_ARDUPILOTMEGA), 0);
  m.onFrame(heartbeat(254, 1, MAV_TYPE_ONBOARD_CONTROLLER, MAV_AUTOPILOT_INVALID), 0);
  TEST_ASSERT_EQUAL(Change::NONE, m.poll(0));
}

// While the link is up, another autopilot does not keep the link up.
static void test_other_autopilot_does_not_keep_link() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(heartbeat(1, 1), 0);
  m.poll(0);
  m.onFrame(heartbeat(2, 1), 2000);
  TEST_ASSERT_EQUAL(Change::LINK_DOWN, m.poll(TIMEOUT_MS));
  TEST_ASSERT_EQUAL_UINT8(1, m.fcSysid());
}

static void test_millis_wrap() {
  FcStateMonitor m(TIMEOUT_MS);
  const uint32_t t0 = 0xFFFFFFFFu - 1000;
  m.onFrame(heartbeat(1, 1), t0);
  TEST_ASSERT_EQUAL(Change::LINK_UP, m.poll(t0));
  TEST_ASSERT_EQUAL(Change::NONE, m.poll(t0 + 2000));  // wrapped
  TEST_ASSERT_EQUAL(Change::LINK_DOWN, m.poll(t0 + TIMEOUT_MS));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_no_heartbeat_no_link);
  RUN_TEST(test_up_then_down_after_timeout);
  RUN_TEST(test_heartbeats_keep_link_up);
  RUN_TEST(test_up_again_after_down);
  RUN_TEST(test_non_autopilot_heartbeats_are_ignored);
  RUN_TEST(test_other_autopilot_does_not_keep_link);
  RUN_TEST(test_millis_wrap);
  return UNITY_END();
}
