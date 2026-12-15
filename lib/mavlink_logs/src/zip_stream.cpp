#include "zip_stream.h"

#include <string.h>

namespace {

// Record signatures and fields of the ZIP format (PKWARE APPNOTE.TXT).
constexpr uint32_t SIG_LOCAL_HEADER = 0x04034b50;
constexpr uint32_t SIG_DATA_DESCRIPTOR = 0x08074b50;
constexpr uint32_t SIG_CENTRAL_HEADER = 0x02014b50;
constexpr uint32_t SIG_END_OF_CENTRAL_DIR = 0x06054b50;
constexpr uint16_t VERSION = 20;             // 2.0: folders and data descriptor
constexpr uint16_t FLAG_DATA_DESCRIPTOR = 0x0008;  // bit 3: crc and sizes come after the data
constexpr uint16_t METHOD_STORE = 0;
constexpr size_t LOCAL_HEADER_LEN = 30;
constexpr size_t DATA_DESCRIPTOR_LEN = 16;
constexpr size_t CENTRAL_HEADER_LEN = 46;
constexpr size_t END_RECORD_LEN = 22;

// CRC-32 table, reflected polynomial 0xEDB88320. Made at compile time, in flash (1 KB).
struct Crc32Table {
  uint32_t v[256];
  constexpr Crc32Table() : v() {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      v[i] = c;
    }
  }
};
constexpr Crc32Table CRC32_TABLE;

// Little-endian writer into a header buffer.
class Le {
public:
  explicit Le(uint8_t* p) : _p(p) {}
  void u16(uint16_t v) {
    *_p++ = uint8_t(v);
    *_p++ = uint8_t(v >> 8);
  }
  void u32(uint32_t v) {
    u16(uint16_t(v));
    u16(uint16_t(v >> 16));
  }

private:
  uint8_t* _p;
};

// Days since 1970-01-01 -> civil date (proleptic Gregorian). Howard Hinnant's algorithm.
void civilFromDays(int64_t z, int& y, unsigned& m, unsigned& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = unsigned(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = int(int64_t(yoe) + era * 400 + (m <= 2 ? 1 : 0));
}

}  // namespace

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
  crc = ~crc;
  for (size_t i = 0; i < len; ++i) crc = CRC32_TABLE.v[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void zipDosDateTime(uint64_t utc_ms, uint16_t& dosDate, uint16_t& dosTime) {
  constexpr uint64_t DOS_EPOCH_MS = 315532800000ULL;  // 1980-01-01 00:00:00 UTC
  if (utc_ms < DOS_EPOCH_MS) {
    dosDate = (0 << 9) | (1 << 5) | 1;  // 1980-01-01
    dosTime = 0;
    return;
  }
  const uint64_t s = utc_ms / 1000;
  const int64_t days = int64_t(s / 86400);
  const unsigned sod = unsigned(s % 86400);
  int y;
  unsigned m, d;
  civilFromDays(days, y, m, d);
  if (y > 2107) y = 2107;  // the DOS year field ends at 1980 + 127
  dosDate = uint16_t(((y - 1980) << 9) | (m << 5) | d);
  dosTime = uint16_t(((sod / 3600) << 11) | (((sod / 60) % 60) << 5) | ((sod % 60) / 2));
}

bool ZipStreamWriter::fail() {
  _failed = true;
  return false;
}

bool ZipStreamWriter::out(const uint8_t* data, size_t len) {
  if (_failed) return false;
  if (uint64_t(_offset) + len > 0xFFFFFFFFull) return fail();  // no ZIP64
  if (len > 0 && !_write(_ctx, data, len)) return fail();
  _offset += uint32_t(len);
  return true;
}

bool ZipStreamWriter::begin(WriteFn write, void* ctx, Entry* entries, size_t capacity) {
  _write = write;
  _ctx = ctx;
  _entries = entries;
  _capacity = capacity;
  _count = 0;
  _offset = 0;
  _inFile = false;
  _finished = false;
  _failed = write == nullptr || entries == nullptr;
  return !_failed;
}

bool ZipStreamWriter::beginFile(const char* name, uint64_t utc_ms) {
  if (_failed || _inFile || _finished) return fail();
  const size_t nameLen = strlen(name);
  if (nameLen == 0 || nameLen > NAME_MAX_LEN || _count == _capacity || _count == 0xFFFF) return fail();

  Entry& e = _entries[_count];
  memcpy(e.name, name, nameLen + 1);
  e.crc = 0;
  e.size = 0;
  e.offset = _offset;
  zipDosDateTime(utc_ms, e.dosDate, e.dosTime);

  uint8_t h[LOCAL_HEADER_LEN];
  Le le(h);
  le.u32(SIG_LOCAL_HEADER);
  le.u16(VERSION);
  le.u16(FLAG_DATA_DESCRIPTOR);
  le.u16(METHOD_STORE);
  le.u16(e.dosTime);
  le.u16(e.dosDate);
  le.u32(0);  // crc: in the data descriptor
  le.u32(0);  // compressed size: in the data descriptor
  le.u32(0);  // size: in the data descriptor
  le.u16(uint16_t(nameLen));
  le.u16(0);  // extra field length
  if (!out(h, sizeof(h)) || !out(reinterpret_cast<const uint8_t*>(name), nameLen)) return false;

  _inFile = true;
  return true;
}

bool ZipStreamWriter::writeData(const uint8_t* data, size_t len) {
  if (_failed || !_inFile) return fail();
  Entry& e = _entries[_count];
  if (uint64_t(e.size) + len > 0xFFFFFFFFull) return fail();
  e.crc = crc32Update(e.crc, data, len);
  e.size += uint32_t(len);
  return out(data, len);
}

bool ZipStreamWriter::endFile() {
  if (_failed || !_inFile) return fail();
  const Entry& e = _entries[_count];

  uint8_t h[DATA_DESCRIPTOR_LEN];
  Le le(h);
  le.u32(SIG_DATA_DESCRIPTOR);
  le.u32(e.crc);
  le.u32(e.size);  // compressed size = size (store)
  le.u32(e.size);
  if (!out(h, sizeof(h))) return false;

  _count++;
  _inFile = false;
  return true;
}

bool ZipStreamWriter::finish() {
  if (_failed || _inFile || _finished) return fail();
  const uint32_t cdOffset = _offset;

  for (size_t i = 0; i < _count; ++i) {
    const Entry& e = _entries[i];
    const size_t nameLen = strlen(e.name);
    uint8_t h[CENTRAL_HEADER_LEN];
    Le le(h);
    le.u32(SIG_CENTRAL_HEADER);
    le.u16(VERSION);  // version made by (MS-DOS / FAT attributes)
    le.u16(VERSION);  // version needed to extract
    le.u16(FLAG_DATA_DESCRIPTOR);
    le.u16(METHOD_STORE);
    le.u16(e.dosTime);
    le.u16(e.dosDate);
    le.u32(e.crc);
    le.u32(e.size);
    le.u32(e.size);
    le.u16(uint16_t(nameLen));
    le.u16(0);  // extra field length
    le.u16(0);  // comment length
    le.u16(0);  // disk number
    le.u16(0);  // internal attributes
    le.u32(0);  // external attributes
    le.u32(e.offset);
    if (!out(h, sizeof(h)) || !out(reinterpret_cast<const uint8_t*>(e.name), nameLen)) return false;
  }

  const uint32_t cdSize = _offset - cdOffset;
  uint8_t h[END_RECORD_LEN];
  Le le(h);
  le.u32(SIG_END_OF_CENTRAL_DIR);
  le.u16(0);  // this disk
  le.u16(0);  // disk with the central directory
  le.u16(uint16_t(_count));
  le.u16(uint16_t(_count));
  le.u32(cdSize);
  le.u32(cdOffset);
  le.u16(0);  // comment length
  if (!out(h, sizeof(h))) return false;

  _finished = true;
  return true;
}
