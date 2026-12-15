#pragma once
// Snapshot of the telemetry: the last frame and the counters of each (sysid, compid, msgid).
// One writer (the FC link task): update() for each frame, tick() often (each loop).
// Many readers (status, later web inspector, LoRa): they get copies, under the lock.

#include <stddef.h>
#include <stdint.h>

#include "frame.h"
#include "lock.h"

struct MsgStats {
  uint8_t sysid;
  uint8_t compid;
  uint32_t msgid;
  uint32_t count;      // frames since the start (wraps at 2^32)
  float hz;            // frames per second in the last full rate window; 0 before the first window
  uint64_t last_t_us;  // t_us of the last frame
};

class TelemetryStore {
public:
  // Storage of one key. Public only for the size: the firmware puts the array in PSRAM.
  struct Slot {
    MsgStats stats;
    uint32_t windowCount;
    Frame last;
  };

  TelemetryStore(Lock& lock, uint32_t rateWindowMs) : _lock(lock), _windowUs(uint64_t(rateWindowMs) * 1000) {}

  // slots must live for the full program run. Call before the first update().
  void begin(Slot* slots, size_t capacity);

  // Writer.
  void update(const Frame& f);
  // Writer. Calculates hz of all keys when a rate window is full. Cheap when it is not.
  void tick(uint64_t now_us);

  // Readers. Copies the stats of up to max keys (in the order of the first frame). Returns the count.
  size_t stats(MsgStats* out, size_t max) const;
  // Readers. Copies the last frame of the key. Returns false when there is no frame of this key.
  bool last(uint8_t sysid, uint8_t compid, uint32_t msgid, Frame& out) const;

  size_t size() const;
  // Frames of new keys when all slots are in use (they are not in the store).
  uint32_t overflow() const;

private:
  Slot* find(uint8_t sysid, uint8_t compid, uint32_t msgid) const;

  Lock& _lock;
  const uint64_t _windowUs;
  Slot* _slots = nullptr;
  size_t _capacity = 0;
  size_t _size = 0;
  uint32_t _overflow = 0;
  bool _windowStarted = false;
  uint64_t _windowStartUs = 0;
};
