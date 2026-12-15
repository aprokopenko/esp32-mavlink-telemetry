#pragma once
// Message metadata of the dialect: msgid -> name and fields (from the MAVLink generator, MAVLINK_MESSAGE_INFO).
// Field order = order in the XML. Each field has its type, array length and offset in the payload.

#include <stddef.h>
#include <stdint.h>

#include "mav.h"

// Returns nullptr when the msgid is not in the dialect.
const mavlink_message_info_t* msgMetaFind(uint32_t msgid);

// Number of messages in the dialect and access by index (sorted by msgid). For tests and listings.
size_t msgMetaCount();
const mavlink_message_info_t& msgMetaAt(size_t index);
