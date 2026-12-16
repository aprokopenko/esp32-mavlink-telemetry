#include "mav_encoder.h"

size_t MavEncoder::encode(mavlink_message_t& msg, uint8_t* out) {
  const mavlink_msg_entry_t* entry = mavlink_get_msg_entry(msg.msgid);
  if (entry == nullptr) return 0;

  mavlink_finalize_message_buffer(&msg, _sysid, _compid, &_status, entry->min_msg_len, entry->max_msg_len,
                                  entry->crc_extra);
  return mavlink_msg_to_send_buffer(out, &msg);
}
