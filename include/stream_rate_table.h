#pragma once
// Rate table of the FC streams (see stream_rate_source.h). One rate for each group.
// The ESP requests these rates from the FC after each link up, and the log keeps not more than these rates.
// Messages that are not here are logged when they come, not more than LOG_MAX_HZ_DEFAULT.
// Budget: ~70 frames/s for 30 min of log (PLAN.md). This table: ~53 frames/s + HEARTBEAT + STATUSTEXT.

#include "mav.h"
#include "stream_rate_source.h"

namespace stream_rate_table {

constexpr uint32_t HZ_10[] = {
  MAVLINK_MSG_ID_ATTITUDE,
};
constexpr uint32_t HZ_5[] = {
  MAVLINK_MSG_ID_GLOBAL_POSITION_INT,
  MAVLINK_MSG_ID_GPS_RAW_INT,
  MAVLINK_MSG_ID_VFR_HUD,
  MAVLINK_MSG_ID_RC_CHANNELS,
  MAVLINK_MSG_ID_SERVO_OUTPUT_RAW,
};
constexpr uint32_t HZ_2[] = {
  MAVLINK_MSG_ID_SYS_STATUS,
  MAVLINK_MSG_ID_BATTERY_STATUS,
  MAVLINK_MSG_ID_EKF_STATUS_REPORT,
  MAVLINK_MSG_ID_VIBRATION,
  MAVLINK_MSG_ID_NAV_CONTROLLER_OUTPUT,
};
constexpr uint32_t HZ_1[] = {
  MAVLINK_MSG_ID_SYSTEM_TIME,
  MAVLINK_MSG_ID_POWER_STATUS,
  MAVLINK_MSG_ID_AHRS2,
  MAVLINK_MSG_ID_ESC_TELEMETRY_1_TO_4,
  MAVLINK_MSG_ID_MISSION_CURRENT,
  MAVLINK_MSG_ID_HOME_POSITION,
  MAVLINK_MSG_ID_WIND,
};

template <typename T, size_t N>
constexpr size_t countOf(const T (&)[N]) {
  return N;
}

constexpr StreamRateGroup GROUPS[] = {
  {10.0f, HZ_10, countOf(HZ_10)},
  {5.0f, HZ_5, countOf(HZ_5)},
  {2.0f, HZ_2, countOf(HZ_2)},
  {1.0f, HZ_1, countOf(HZ_1)},
};

}  // namespace stream_rate_table

constexpr const StreamRateGroup* STREAM_RATE_GROUPS = stream_rate_table::GROUPS;
constexpr size_t STREAM_RATE_GROUP_COUNT = stream_rate_table::countOf(stream_rate_table::GROUPS);
