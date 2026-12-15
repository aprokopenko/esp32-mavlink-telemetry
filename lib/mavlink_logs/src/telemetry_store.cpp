#include "telemetry_store.h"

void TelemetryStore::begin(Slot* slots, size_t capacity) {
  LockGuard g(_lock);
  _slots = slots;
  _capacity = slots != nullptr ? capacity : 0;
  _size = 0;
  _overflow = 0;
  _windowStarted = false;
}

TelemetryStore::Slot* TelemetryStore::find(uint8_t sysid, uint8_t compid, uint32_t msgid) const {
  for (size_t i = 0; i < _size; ++i) {
    Slot& s = _slots[i];
    if (s.stats.msgid == msgid && s.stats.sysid == sysid && s.stats.compid == compid) return &s;
  }
  return nullptr;
}

void TelemetryStore::update(const Frame& f) {
  const uint8_t sysid = static_cast<uint8_t>(f.msg.sysid);
  const uint8_t compid = f.msg.compid;

  LockGuard g(_lock);
  Slot* s = find(sysid, compid, f.msg.msgid);
  if (s == nullptr) {
    if (_size == _capacity) {
      _overflow++;
      return;
    }
    s = &_slots[_size++];
    s->stats = MsgStats{sysid, compid, f.msg.msgid, 0, 0.0f, 0};
    s->windowCount = 0;
  }
  s->stats.count++;
  s->stats.last_t_us = f.t_us;
  s->windowCount++;
  s->last = f;
}

void TelemetryStore::tick(uint64_t now_us) {
  LockGuard g(_lock);
  if (!_windowStarted) {
    // Frames before the first window are not in the rate: we do not know when they started.
    _windowStarted = true;
    _windowStartUs = now_us;
    for (size_t i = 0; i < _size; ++i) _slots[i].windowCount = 0;
    return;
  }

  const uint64_t elapsed = now_us - _windowStartUs;
  if (elapsed < _windowUs) return;

  for (size_t i = 0; i < _size; ++i) {
    Slot& s = _slots[i];
    s.stats.hz = float(double(s.windowCount) * 1e6 / double(elapsed));
    s.windowCount = 0;
  }
  _windowStartUs = now_us;
}

size_t TelemetryStore::stats(MsgStats* out, size_t max) const {
  LockGuard g(_lock);
  const size_t n = _size < max ? _size : max;
  for (size_t i = 0; i < n; ++i) out[i] = _slots[i].stats;
  return n;
}

bool TelemetryStore::last(uint8_t sysid, uint8_t compid, uint32_t msgid, Frame& out) const {
  LockGuard g(_lock);
  const Slot* s = find(sysid, compid, msgid);
  if (s == nullptr) return false;
  out = s->last;
  return true;
}

size_t TelemetryStore::size() const {
  LockGuard g(_lock);
  return _size;
}

uint32_t TelemetryStore::overflow() const {
  LockGuard g(_lock);
  return _overflow;
}
