#pragma once
// Frame -> one CSV line, for any message of the dialect (no code for each message).
//
// Columns: t_us,sys,comp,<all fields in XML order>
// - arrays: one column for each item, name_0 ... name_N-1;
// - uint8_t[] / int8_t[] with CSV_HEX_ARRAY_MIN or more items (binary data, ids): one column "name",
//   2 lowercase hex digits for each byte, all bytes (for example "0a1bff00");
// - char[]: text in double quotes, " -> "", control bytes -> '?';
// - float: %.7g, double: %.15g (short text; an exact round trip needs %.9g / %.17g), integers: decimal.
// Each line ends with '\n'.

#include <stddef.h>

#include "frame.h"

// Byte arrays from this length are one hex column. Shorter byte arrays (ESC temperatures, CPU cores)
// are one column for each item.
constexpr unsigned CSV_HEX_ARRAY_MIN = 11;

// Buffer size that is enough for the header and for any row of any message of the dialect.
// test_csv_row checks it against all messages.
constexpr size_t CSV_ROW_MAX = 2048;  // max header 1339 B, max row 949 B at this time

// Write the header line to buf. Returns the length (without the '\0'), or 0 when buf is too small.
size_t csvHeader(const mavlink_message_info_t& info, char* buf, size_t size);

// Write the row of the frame to buf. info must be the metadata of f.msg.msgid.
// Payload bytes after f.msg.len are read as zero: MAVLink 2 removes the zero bytes at the end of
// the payload, and mavlink_finalize_message() writes the CRC there.
// Returns the length (without the '\0'), or 0 when buf is too small. Never writes a part of a line.
size_t csvRow(const Frame& f, const mavlink_message_info_t& info, char* buf, size_t size);

// The longest possible row of this message (without the '\0'). Use it to keep space in a buffer.
size_t csvRowMaxLen(const mavlink_message_info_t& info);
