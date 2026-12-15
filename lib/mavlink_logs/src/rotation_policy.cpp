#include "rotation_policy.h"

namespace {

bool aboveQuota(const RotationInput& in) {
  // Multiply, not divide: no rounding error. 64 bit is enough for any flash size here.
  return in.usedBytes * 100 > in.totalBytes * in.quotaPct;
}

// Key of age: smaller = older.
bool older(uint32_t sessionA, uint16_t partA, uint32_t sessionB, uint16_t partB) {
  return sessionA != sessionB ? sessionA < sessionB : partA < partB;
}

}  // namespace

RotationAction rotationNext(const RotationInput& in) {
  if (!aboveQuota(in)) return {RotationAction::NONE, 0, 0};

  bool found = false;
  RotationAction best{RotationAction::STUCK, 0, 0};

  for (size_t i = 0; i < in.sessionCount; ++i) {
    const SessionParts& s = in.sessions[i];
    const bool current = s.session == in.currentSession;

    RotationAction candidate;
    if (s.partCount == 0) {
      if (current) continue;  // the current session can have no part yet: keep it
      candidate = {RotationAction::DELETE_SESSION, s.session, 0};
    } else {
      if (current && s.oldestPart >= in.currentPart) continue;  // only the current part is left
      candidate = {RotationAction::DELETE_PART, s.session, s.oldestPart};
    }

    if (!found || older(candidate.session, candidate.part, best.session, best.part)) {
      best = candidate;
      found = true;
    }
  }
  return best;  // STUCK when nothing was found
}
