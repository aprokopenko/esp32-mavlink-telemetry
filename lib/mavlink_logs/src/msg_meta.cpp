#include "msg_meta.h"

namespace {

// The one copy of the metadata table in flash. Do not use MAVLINK_USE_MESSAGE_INFO /
// mavlink_get_message_info_by_id(): it is static inline, so each .cpp file that calls it gets its own table.
const mavlink_message_info_t MSG_INFO[] = MAVLINK_MESSAGE_INFO;
constexpr size_t MSG_COUNT = sizeof(MSG_INFO) / sizeof(MSG_INFO[0]);

}  // namespace

const mavlink_message_info_t* msgMetaFind(uint32_t msgid) {
  // Binary search: the generator sorts the table by msgid.
  size_t low = 0;
  size_t high = MSG_COUNT;
  while (low < high) {
    const size_t mid = (low + high) / 2;
    if (MSG_INFO[mid].msgid < msgid) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  return (low < MSG_COUNT && MSG_INFO[low].msgid == msgid) ? &MSG_INFO[low] : nullptr;
}

size_t msgMetaCount() { return MSG_COUNT; }

const mavlink_message_info_t& msgMetaAt(size_t index) { return MSG_INFO[index]; }
