// Host tests for FcStateMonitor: pio test -e native -f test_fc_state_monitor

#include <unity.h>

#include "fc_state_monitor.h"

namespace {

constexpr uint32_t TIMEOUT_MS = 3000;
constexpr uint64_t MS = 1000;
constexpr uint64_t UTC_2026_MS = 1798000000000ULL;  // 2026-12

constexpr uint32_t STABILIZE = 0;
constexpr uint32_t LOITER = 5;

Frame heartbeat(uint64_t t_us, uint8_t sysid = 1, uint8_t compid = 1, bool armed = false, uint32_t mode = STABILIZE,
                uint8_t type = MAV_TYPE_QUADROTOR, uint8_t autopilot = MAV_AUTOPILOT_ARDUPILOTMEGA) {
  Frame f;
  f.t_us = t_us;
  const uint8_t baseMode = MAV_MODE_FLAG_CUSTOM_MODE_ENABLED | (armed ? MAV_MODE_FLAG_SAFETY_ARMED : 0);
  mavlink_msg_heartbeat_pack_chan(sysid, compid, MAVLINK_COMM_1, &f.msg, type, autopilot, baseMode, mode,
                                  MAV_STATE_STANDBY);
  return f;
}

Frame systemTime(uint64_t t_us, uint64_t utc_us, uint8_t sysid = 1) {
  Frame f;
  f.t_us = t_us;
  mavlink_msg_system_time_pack_chan(sysid, 1, MAVLINK_COMM_1, &f.msg, utc_us, 12345);
  return f;
}

Frame attitude(uint64_t t_us) {
  Frame f;
  f.t_us = t_us;
  mavlink_msg_attitude_pack_chan(1, 1, MAVLINK_COMM_1, &f.msg, 1, 0, 0, 0, 0, 0, 0);
  return f;
}

// Takes one event and checks its type. Returns it.
DeviceEvent expectEvent(FcStateMonitor& m, DeviceEventType type) {
  DeviceEvent ev{};
  TEST_ASSERT_TRUE_MESSAGE(m.nextEvent(ev), "no event");
  TEST_ASSERT_EQUAL_STRING(deviceEventTypeName(type), deviceEventTypeName(ev.type));
  return ev;
}

void expectNoEvent(FcStateMonitor& m) {
  DeviceEvent ev;
  TEST_ASSERT_FALSE(m.nextEvent(ev));
}

// Monitor with the link up at t = 0 (the LINK_UP event is taken).
FcStateMonitor& linkedUp(FcStateMonitor& m, bool armed = false, uint32_t mode = STABILIZE) {
  m.onFrame(heartbeat(0, 1, 1, armed, mode));
  expectEvent(m, DeviceEventType::LINK_UP);
  return m;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_no_heartbeat_no_link() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(attitude(10));
  m.poll(10 * 1000 * MS);
  expectNoEvent(m);
  TEST_ASSERT_FALSE(m.linkUp());
}

static void test_link_up_has_fc_and_state() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(heartbeat(100, 1, 1, true, LOITER));
  const DeviceEvent ev = expectEvent(m, DeviceEventType::LINK_UP);
  expectNoEvent(m);  // the first state is in LINK_UP, not as ARMED / MODE_CHANGED
  TEST_ASSERT_EQUAL_UINT64(100, ev.t_us);
  TEST_ASSERT_EQUAL_UINT8(1, ev.data.link.sysid);
  TEST_ASSERT_EQUAL_UINT8(1, ev.data.link.compid);
  TEST_ASSERT_EQUAL_UINT8(MAV_TYPE_QUADROTOR, ev.data.link.mavType);
  TEST_ASSERT_EQUAL_UINT8(MAV_AUTOPILOT_ARDUPILOTMEGA, ev.data.link.autopilot);
  TEST_ASSERT_TRUE(ev.data.link.armed);
  TEST_ASSERT_EQUAL_UINT32(LOITER, ev.data.link.mode);
  TEST_ASSERT_TRUE(m.linkUp());
}

static void test_down_after_timeout() {
  FcStateMonitor m(TIMEOUT_MS);
  linkedUp(m);
  m.poll(TIMEOUT_MS * MS - 1);
  expectNoEvent(m);
  m.poll(TIMEOUT_MS * MS);
  const DeviceEvent ev = expectEvent(m, DeviceEventType::LINK_DOWN);
  TEST_ASSERT_EQUAL_UINT64(TIMEOUT_MS * MS, ev.t_us);
  TEST_ASSERT_EQUAL_UINT8(1, ev.data.link.sysid);
  TEST_ASSERT_FALSE(m.linkUp());
  m.poll(2 * TIMEOUT_MS * MS);
  expectNoEvent(m);
}

static void test_heartbeats_keep_link_up() {
  FcStateMonitor m(TIMEOUT_MS);
  linkedUp(m);
  for (uint64_t t = 1000; t <= 20000; t += 1000) {
    m.onFrame(heartbeat(t * MS));
    m.poll((t + 500) * MS);
  }
  expectNoEvent(m);
}

static void test_up_again_after_down() {
  FcStateMonitor m(TIMEOUT_MS);
  linkedUp(m);
  m.poll(TIMEOUT_MS * MS);
  expectEvent(m, DeviceEventType::LINK_DOWN);
  m.onFrame(heartbeat(10000 * MS));
  expectEvent(m, DeviceEventType::LINK_UP);
}

// GCS, companion (autopilot INVALID) and the ESP itself are not the FC.
static void test_non_autopilot_heartbeats_are_ignored() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(heartbeat(0, 255, 190, false, 0, MAV_TYPE_GCS, MAV_AUTOPILOT_INVALID));
  m.onFrame(heartbeat(0, 255, 190, false, 0, MAV_TYPE_GCS, MAV_AUTOPILOT_ARDUPILOTMEGA));
  m.onFrame(heartbeat(0, 254, 1, false, 0, MAV_TYPE_ONBOARD_CONTROLLER, MAV_AUTOPILOT_INVALID));
  expectNoEvent(m);
}

// While the link is up, another autopilot does not keep the link up and does not change the state.
static void test_other_autopilot_is_ignored() {
  FcStateMonitor m(TIMEOUT_MS);
  linkedUp(m);
  m.onFrame(heartbeat(2000 * MS, 2, 1, true, LOITER));
  expectNoEvent(m);
  m.poll(TIMEOUT_MS * MS);
  expectEvent(m, DeviceEventType::LINK_DOWN);
  TEST_ASSERT_EQUAL_UINT8(1, m.fcSysid());
}

static void test_arm_and_disarm() {
  FcStateMonitor m(TIMEOUT_MS);
  linkedUp(m, false, LOITER);
  m.onFrame(heartbeat(1000 * MS, 1, 1, true, LOITER));
  DeviceEvent ev = expectEvent(m, DeviceEventType::ARMED);
  TEST_ASSERT_EQUAL_UINT64(1000 * MS, ev.t_us);
  TEST_ASSERT_EQUAL_UINT32(LOITER, ev.data.mode.to);
  m.onFrame(heartbeat(2000 * MS, 1, 1, true, LOITER));
  expectNoEvent(m);
  m.onFrame(heartbeat(3000 * MS, 1, 1, false, LOITER));
  expectEvent(m, DeviceEventType::DISARMED);
  TEST_ASSERT_FALSE(m.armed());
}

static void test_mode_change() {
  FcStateMonitor m(TIMEOUT_MS);
  linkedUp(m);
  m.onFrame(heartbeat(1000 * MS, 1, 1, false, LOITER));
  const DeviceEvent ev = expectEvent(m, DeviceEventType::MODE_CHANGED);
  TEST_ASSERT_EQUAL_UINT32(STABILIZE, ev.data.mode.from);
  TEST_ASSERT_EQUAL_UINT32(LOITER, ev.data.mode.to);
  TEST_ASSERT_EQUAL_UINT32(LOITER, m.mode());
  m.onFrame(heartbeat(2000 * MS, 1, 1, false, LOITER));
  expectNoEvent(m);
}

// Mode and arm in one HEARTBEAT: two events.
static void test_mode_and_arm_together() {
  FcStateMonitor m(TIMEOUT_MS);
  linkedUp(m);
  m.onFrame(heartbeat(1000 * MS, 1, 1, true, LOITER));
  expectEvent(m, DeviceEventType::MODE_CHANGED);
  expectEvent(m, DeviceEventType::ARMED);
  expectNoEvent(m);
}

static void test_fc_time_once_per_link_up() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(systemTime(0, UTC_2026_MS * 1000));  // before link up: ignored
  expectNoEvent(m);

  linkedUp(m);
  m.onFrame(systemTime(500 * MS, 0));  // no GPS time
  expectNoEvent(m);
  m.onFrame(systemTime(1000 * MS, UTC_2026_MS * 1000, 2));  // not the FC
  expectNoEvent(m);
  m.onFrame(systemTime(1500 * MS, UTC_2026_MS * 1000));
  const DeviceEvent ev = expectEvent(m, DeviceEventType::FC_TIME);
  TEST_ASSERT_EQUAL_UINT64(1500 * MS, ev.t_us);
  TEST_ASSERT_EQUAL_UINT64(UTC_2026_MS, ev.data.fcTime.utc_ms);
  m.onFrame(systemTime(2500 * MS, (UTC_2026_MS + 1000) * 1000));
  expectNoEvent(m);

  // After a link down and up: again (the FC can be another one, or rebooted).
  m.poll(10000 * MS);
  expectEvent(m, DeviceEventType::LINK_DOWN);
  m.onFrame(heartbeat(11000 * MS));
  expectEvent(m, DeviceEventType::LINK_UP);
  m.onFrame(systemTime(11500 * MS, UTC_2026_MS * 1000));
  expectEvent(m, DeviceEventType::FC_TIME);
}

static void test_overflow_when_not_taken() {
  FcStateMonitor m(TIMEOUT_MS);
  m.onFrame(heartbeat(0));  // LINK_UP
  m.onFrame(heartbeat(1, 1, 1, true, 1));  // 2
  m.onFrame(heartbeat(2, 1, 1, false, 2));  // 2 -> 5 events, 4 kept
  TEST_ASSERT_EQUAL_UINT32(1, m.overflow());
  expectEvent(m, DeviceEventType::LINK_UP);  // the oldest are kept
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_no_heartbeat_no_link);
  RUN_TEST(test_link_up_has_fc_and_state);
  RUN_TEST(test_down_after_timeout);
  RUN_TEST(test_heartbeats_keep_link_up);
  RUN_TEST(test_up_again_after_down);
  RUN_TEST(test_non_autopilot_heartbeats_are_ignored);
  RUN_TEST(test_other_autopilot_is_ignored);
  RUN_TEST(test_arm_and_disarm);
  RUN_TEST(test_mode_change);
  RUN_TEST(test_mode_and_arm_together);
  RUN_TEST(test_fc_time_once_per_link_up);
  RUN_TEST(test_overflow_when_not_taken);
  return UNITY_END();
}
