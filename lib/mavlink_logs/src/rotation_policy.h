#pragma once
// Which log data to delete when the log partition is too full. Pure logic: the logger scans the
// partition, gives the list here, and does the action. It calls again until the action is NONE.
//
// Order of age: session number, then part number (both only increase). A session without parts has
// the key (session, 0): it is older than its own parts. The current part is never deleted.

#include <stddef.h>
#include <stdint.h>

// Parts of one session folder that are on the flash.
struct SessionParts {
  uint32_t session;
  uint16_t oldestPart;  // the smallest part number on the flash; not used when partCount == 0
  uint16_t partCount;   // 0: only meta.txt / events.csv are left
};

struct RotationInput {
  const SessionParts* sessions;
  size_t sessionCount;
  uint32_t currentSession;
  uint16_t currentPart;
  uint64_t usedBytes;
  uint64_t totalBytes;
  uint8_t quotaPct;  // delete when used > total * quotaPct / 100
};

struct RotationAction {
  enum Kind : uint8_t {
    NONE,            // used space is in the quota
    DELETE_PART,     // delete all files <session>/*.<part>.csv
    DELETE_SESSION,  // delete the folder <session> (it has no parts and it is not the current session)
    STUCK,           // above the quota, but only the current part is left: nothing to delete
  };
  Kind kind;
  uint32_t session;
  uint16_t part;
};

RotationAction rotationNext(const RotationInput& in);
