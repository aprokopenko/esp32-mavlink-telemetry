#include "csv_row.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {

// Appends to a buffer. Always keeps one byte for the '\0'. After the first overflow ok = false.
class Out {
public:
  Out(char* buf, size_t size) : _buf(buf), _size(size) {}

  void put(char c) {
    if (_len + 1 < _size) {
      _buf[_len++] = c;
    } else {
      _ok = false;
    }
  }

  void print(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    if (!_ok) return;
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(_buf + _len, _size - _len, fmt, ap);
    va_end(ap);
    if (n < 0 || size_t(n) >= _size - _len) {
      _ok = false;
    } else {
      _len += size_t(n);
    }
  }

  // Returns the line length, or 0 (and an empty string) after an overflow.
  size_t finish() {
    if (_size == 0) return 0;
    if (!_ok) _len = 0;
    _buf[_len] = '\0';
    return _len;
  }

private:
  char* _buf;
  size_t _size;
  size_t _len = 0;
  bool _ok = true;
};

size_t typeSize(mavlink_message_type_t type) {
  switch (type) {
    case MAVLINK_TYPE_CHAR:
    case MAVLINK_TYPE_UINT8_T:
    case MAVLINK_TYPE_INT8_T:
      return 1;
    case MAVLINK_TYPE_UINT16_T:
    case MAVLINK_TYPE_INT16_T:
      return 2;
    case MAVLINK_TYPE_UINT32_T:
    case MAVLINK_TYPE_INT32_T:
    case MAVLINK_TYPE_FLOAT:
      return 4;
    case MAVLINK_TYPE_UINT64_T:
    case MAVLINK_TYPE_INT64_T:
    case MAVLINK_TYPE_DOUBLE:
      return 8;
  }
  return 1;
}

// The longest text of one value of this type.
size_t valueMaxLen(mavlink_message_type_t type) {
  switch (type) {
    case MAVLINK_TYPE_CHAR: return 4;      // one char: "x" or """"
    case MAVLINK_TYPE_UINT8_T: return 3;   // 255
    case MAVLINK_TYPE_INT8_T: return 4;    // -128
    case MAVLINK_TYPE_UINT16_T: return 5;  // 65535
    case MAVLINK_TYPE_INT16_T: return 6;   // -32768
    case MAVLINK_TYPE_UINT32_T: return 10;
    case MAVLINK_TYPE_INT32_T: return 11;
    case MAVLINK_TYPE_UINT64_T: return 20;
    case MAVLINK_TYPE_INT64_T: return 20;
    case MAVLINK_TYPE_FLOAT: return 14;   // -1.234567e-38 (%.7g)
    case MAVLINK_TYPE_DOUBLE: return 23;  // -1.23456789012345e-308 (%.15g)
  }
  return 0;
}

// Text fields: a char[] is one column, not an array of columns.
bool isText(const mavlink_field_info_t& fi) { return fi.type == MAVLINK_TYPE_CHAR; }

// Long byte arrays (binary data, ids): one hex column, not one column for each byte.
bool isHex(const mavlink_field_info_t& fi) {
  return (fi.type == MAVLINK_TYPE_UINT8_T || fi.type == MAVLINK_TYPE_INT8_T) &&
         fi.array_length >= CSV_HEX_ARRAY_MIN;
}

template <typename T>
T readAt(const char* payload, size_t offset) {
  T v;
  memcpy(&v, payload + offset, sizeof(v));  // the payload is not aligned
  return v;
}

void printValue(Out& out, mavlink_message_type_t type, const char* payload, size_t offset) {
  switch (type) {
    case MAVLINK_TYPE_CHAR:  // not used: char fields go through printText()
    case MAVLINK_TYPE_UINT8_T: out.print("%u", unsigned(readAt<uint8_t>(payload, offset))); break;
    case MAVLINK_TYPE_INT8_T: out.print("%d", int(readAt<int8_t>(payload, offset))); break;
    case MAVLINK_TYPE_UINT16_T: out.print("%u", unsigned(readAt<uint16_t>(payload, offset))); break;
    case MAVLINK_TYPE_INT16_T: out.print("%d", int(readAt<int16_t>(payload, offset))); break;
    case MAVLINK_TYPE_UINT32_T: out.print("%" PRIu32, readAt<uint32_t>(payload, offset)); break;
    case MAVLINK_TYPE_INT32_T: out.print("%" PRId32, readAt<int32_t>(payload, offset)); break;
    case MAVLINK_TYPE_UINT64_T: out.print("%" PRIu64, readAt<uint64_t>(payload, offset)); break;
    case MAVLINK_TYPE_INT64_T: out.print("%" PRId64, readAt<int64_t>(payload, offset)); break;
    case MAVLINK_TYPE_FLOAT: out.print("%.7g", double(readAt<float>(payload, offset))); break;
    case MAVLINK_TYPE_DOUBLE: out.print("%.15g", readAt<double>(payload, offset)); break;
  }
}

// char[len]: stops at the first '\0' (a full field has no '\0').
void printText(Out& out, const char* payload, size_t offset, size_t len) {
  out.put('"');
  for (size_t i = 0; i < len; ++i) {
    // unsigned: char is signed on x86 and unsigned on Xtensa. Bytes >= 0x80 (UTF-8) stay.
    const unsigned char c = static_cast<unsigned char>(payload[offset + i]);
    if (c == '\0') break;
    if (c == '"') {
      out.put('"');
      out.put('"');
    } else if (c < 0x20 || c == 0x7F) {
      out.put('?');  // no line breaks or control bytes in the CSV
    } else {
      out.put(static_cast<char>(c));
    }
  }
  out.put('"');
}

// All bytes, 2 lowercase hex digits each, no separator.
void printHex(Out& out, const char* payload, size_t offset, size_t len) {
  static const char DIGITS[] = "0123456789abcdef";
  for (size_t i = 0; i < len; ++i) {
    const unsigned char b = static_cast<unsigned char>(payload[offset + i]);
    out.put(DIGITS[b >> 4]);
    out.put(DIGITS[b & 0x0F]);
  }
}

}  // namespace

size_t csvHeader(const mavlink_message_info_t& info, char* buf, size_t size) {
  Out out(buf, size);
  out.print("t_us,sys,comp");
  for (unsigned i = 0; i < info.num_fields; ++i) {
    const mavlink_field_info_t& fi = info.fields[i];
    if (fi.array_length == 0 || isText(fi) || isHex(fi)) {
      out.print(",%s", fi.name);
    } else {
      for (unsigned k = 0; k < fi.array_length; ++k) out.print(",%s_%u", fi.name, k);
    }
  }
  out.put('\n');
  return out.finish();
}

size_t csvRow(const Frame& f, const mavlink_message_info_t& info, char* buf, size_t size) {
  // Full payload: bytes after len are zero. The field offsets of the metadata can be after len.
  char payload[MAVLINK_MAX_PAYLOAD_LEN];
  const size_t len = f.msg.len < sizeof(payload) ? f.msg.len : sizeof(payload);
  memcpy(payload, _MAV_PAYLOAD(&f.msg), len);
  memset(payload + len, 0, sizeof(payload) - len);

  Out out(buf, size);
  out.print("%" PRIu64 ",%u,%u", f.t_us, unsigned(f.msg.sysid), unsigned(f.msg.compid));
  for (unsigned i = 0; i < info.num_fields; ++i) {
    const mavlink_field_info_t& fi = info.fields[i];
    out.put(',');
    if (isText(fi)) {
      printText(out, payload, fi.wire_offset, fi.array_length == 0 ? 1 : fi.array_length);
    } else if (isHex(fi)) {
      printHex(out, payload, fi.wire_offset, fi.array_length);
    } else if (fi.array_length == 0) {
      printValue(out, fi.type, payload, fi.wire_offset);
    } else {
      const size_t step = typeSize(fi.type);
      for (unsigned k = 0; k < fi.array_length; ++k) {
        if (k > 0) out.put(',');
        printValue(out, fi.type, payload, fi.wire_offset + k * step);
      }
    }
  }
  out.put('\n');
  return out.finish();
}

size_t csvRowMaxLen(const mavlink_message_info_t& info) {
  size_t len = 20 + 1 + 3 + 1 + 3;  // t_us,sys,comp
  for (unsigned i = 0; i < info.num_fields; ++i) {
    const mavlink_field_info_t& fi = info.fields[i];
    if (isText(fi)) {
      const size_t n = fi.array_length == 0 ? 1 : fi.array_length;
      len += 1 + 2 + 2 * n;  // comma, quotes, each char can be ""
    } else if (isHex(fi)) {
      len += 1 + 2 * fi.array_length;  // comma, 2 hex digits for each byte
    } else {
      const size_t n = fi.array_length == 0 ? 1 : fi.array_length;
      len += n * (1 + valueMaxLen(fi.type));  // comma + value
    }
  }
  return len + 1;  // '\n'
}
