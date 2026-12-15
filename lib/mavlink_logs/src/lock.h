#pragma once
// Lock for data that more than one task uses. The core library has no RTOS code:
// the firmware gives a FreeRTOS mutex, the tests give NullLock.

class Lock {
public:
  virtual ~Lock() = default;
  virtual void lock() = 0;
  virtual void unlock() = 0;
};

// For one thread (tests).
class NullLock : public Lock {
public:
  void lock() override {}
  void unlock() override {}
};

// Locks in the constructor, unlocks in the destructor.
class LockGuard {
public:
  explicit LockGuard(Lock& lock) : _lock(lock) { _lock.lock(); }
  ~LockGuard() { _lock.unlock(); }
  LockGuard(const LockGuard&) = delete;
  LockGuard& operator=(const LockGuard&) = delete;

private:
  Lock& _lock;
};
