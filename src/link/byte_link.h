#pragma once
// Byte stream to and from the FC. UART now; a fake in tests; maybe UDP later.

#include <stddef.h>
#include <stdint.h>

class ByteLink {
 public:
  virtual ~ByteLink() = default;
  virtual bool begin() = 0;
  // Non-blocking. Returns the number of bytes read (0 when no data).
  virtual size_t read(uint8_t* buf, size_t len) = 0;
  // Returns the number of bytes written.
  virtual size_t write(const uint8_t* buf, size_t len) = 0;
};
