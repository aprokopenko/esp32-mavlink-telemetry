#pragma once
// Streaming ZIP writer: method "store" (no compression), sizes and CRC after the data (data descriptor).
// - The size and the CRC of a file are not necessary before its data: a file can grow while it is
//   in the archive (the current log part), and the archive goes out in pieces with no temporary file.
// - The writer does not open files and does not send: it gives all bytes to a write function
//   (HTTP chunk, memory buffer in tests).
// - The central directory at the end needs one ZipEntry for each file: the caller gives the array.
// - No ZIP64: each file and the full archive must be less than 4 GB (the log partition is ~11 MB).
//
// Use: begin() -> for each file { beginFile(), writeData()..., endFile() } -> finish().
// After an error (write function returned false, too many files, wrong order) all calls return false.

#include <stddef.h>
#include <stdint.h>

// CRC-32 (IEEE 802.3, as in ZIP and gzip). Start with crc = 0; give the result back to continue.
uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len);

// UTC milliseconds -> MS-DOS date and time of ZIP (2 s resolution). Times before 1980 -> 1980-01-01 00:00.
void zipDosDateTime(uint64_t utc_ms, uint16_t& dosDate, uint16_t& dosTime);

class ZipStreamWriter {
public:
  // Returns false when the bytes cannot go out (for example, the HTTP client closed the connection).
  using WriteFn = bool (*)(void* ctx, const uint8_t* data, size_t len);

  // Path in the archive, for example "S0007/ATTITUDE.001.csv". ASCII, '/' between folders.
  static constexpr size_t NAME_MAX_LEN = 63;

  struct Entry {
    char name[NAME_MAX_LEN + 1];
    uint32_t crc;
    uint32_t size;
    uint32_t offset;  // offset of the local header in the archive
    uint16_t dosDate;
    uint16_t dosTime;
  };

  // entries: space for the central directory; it must live until finish().
  bool begin(WriteFn write, void* ctx, Entry* entries, size_t capacity);

  // utc_ms: modification time of the file (0 = unknown -> 1980-01-01).
  bool beginFile(const char* name, uint64_t utc_ms);
  bool writeData(const uint8_t* data, size_t len);
  bool endFile();

  // Writes the central directory and the end record. The archive is complete after it.
  bool finish();

  bool failed() const { return _failed; }
  uint32_t bytesWritten() const { return _offset; }
  size_t fileCount() const { return _count; }

private:
  bool out(const uint8_t* data, size_t len);
  bool fail();

  WriteFn _write = nullptr;
  void* _ctx = nullptr;
  Entry* _entries = nullptr;
  size_t _capacity = 0;
  size_t _count = 0;
  uint32_t _offset = 0;
  bool _inFile = false;
  bool _finished = false;
  bool _failed = false;
};
