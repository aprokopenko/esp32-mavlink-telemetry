// Host tests for rotation_policy: pio test -e native -f test_rotation

#include <unity.h>

#include "rotation_policy.h"

namespace {

constexpr uint64_t TOTAL = 10000;

RotationInput input(const SessionParts* s, size_t n, uint32_t curSession, uint16_t curPart, uint64_t used) {
  return RotationInput{s, n, curSession, curPart, used, TOTAL, 90};
}

void assertAction(RotationAction::Kind kind, uint32_t session, uint16_t part, const RotationAction& a) {
  TEST_ASSERT_EQUAL_UINT8(kind, a.kind);
  TEST_ASSERT_EQUAL_UINT32(session, a.session);
  TEST_ASSERT_EQUAL_UINT16(part, a.part);
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_in_quota_does_nothing() {
  const SessionParts s[] = {{5, 1, 3}, {6, 1, 1}};
  TEST_ASSERT_EQUAL_UINT8(RotationAction::NONE, rotationNext(input(s, 2, 6, 1, 9000)).kind);  // exactly 90 %
}

static void test_oldest_part_of_oldest_session() {
  const SessionParts s[] = {{6, 1, 2}, {5, 3, 2}, {7, 1, 1}};  // order in the list does not matter
  assertAction(RotationAction::DELETE_PART, 5, 3, rotationNext(input(s, 3, 7, 1, 9001)));
}

static void test_empty_old_session_first() {
  // Session 4 has no parts left: it is older than all parts of session 5.
  const SessionParts s[] = {{5, 1, 2}, {4, 0, 0}, {6, 1, 1}};
  assertAction(RotationAction::DELETE_SESSION, 4, 0, rotationNext(input(s, 3, 6, 1, 9500)));
}

static void test_old_parts_of_current_session() {
  // Only the current session is on the flash: delete its old parts, not the current one.
  const SessionParts s[] = {{9, 2, 4}};  // parts 2..5
  assertAction(RotationAction::DELETE_PART, 9, 2, rotationNext(input(s, 1, 9, 5, 9500)));
}

static void test_current_part_is_never_deleted() {
  const SessionParts s[] = {{9, 5, 1}};
  TEST_ASSERT_EQUAL_UINT8(RotationAction::STUCK, rotationNext(input(s, 1, 9, 5, 9900)).kind);
}

static void test_current_session_without_parts_is_kept() {
  // Just after the start: the current session has no part file yet.
  const SessionParts s[] = {{9, 0, 0}};
  TEST_ASSERT_EQUAL_UINT8(RotationAction::STUCK, rotationNext(input(s, 1, 9, 1, 9900)).kind);
}

static void test_no_sessions_above_quota_is_stuck() {
  // Other files use the space (not log files): the policy cannot help.
  TEST_ASSERT_EQUAL_UINT8(RotationAction::STUCK, rotationNext(input(nullptr, 0, 1, 1, 9900)).kind);
}

static void test_repeated_calls_free_in_time_order() {
  // Simulate the logger: do the action, update the list, call again. Each part = 1000 bytes.
  SessionParts s[] = {{3, 1, 2}, {4, 1, 2}, {5, 1, 3}};  // current: session 5, part 3
  uint64_t used = 7 * 1000 + 2500;                        // 95 %
  const uint32_t expectSession[] = {3, 3, 3, 4};
  const uint16_t expectPart[] = {1, 2, 0, 1};
  const RotationAction::Kind expectKind[] = {RotationAction::DELETE_PART, RotationAction::DELETE_PART,
                                             RotationAction::DELETE_SESSION, RotationAction::DELETE_PART};
  for (int step = 0; step < 4; ++step) {
    const RotationAction a = rotationNext(RotationInput{s, 3, 5, 3, used, TOTAL, 70});
    assertAction(expectKind[step], expectSession[step], expectPart[step], a);
    for (SessionParts& p : s) {
      if (p.session != a.session) continue;
      if (a.kind == RotationAction::DELETE_PART) {
        p.oldestPart++;
        p.partCount--;
        used -= 1000;
      } else {
        p.session = 0xFFFFFFFF;  // folder gone: never matches again
        p.partCount = 1;
        p.oldestPart = 0xFFFF;
      }
    }
  }
  // 9500 - 3 * 1000 = 6500 <= 70 % of 10000: done.
  TEST_ASSERT_EQUAL_UINT8(RotationAction::NONE, rotationNext(RotationInput{s, 3, 5, 3, used, TOTAL, 70}).kind);
}

static void test_large_flash_no_overflow() {
  // 16 MB flash, 99 %: no 64-bit overflow in used * 100.
  const SessionParts s[] = {{1, 1, 2}};
  const RotationInput in{s, 1, 1, 2, 16ULL * 1024 * 1024 * 99 / 100 + 1, 16ULL * 1024 * 1024, 99};
  assertAction(RotationAction::DELETE_PART, 1, 1, rotationNext(in));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_in_quota_does_nothing);
  RUN_TEST(test_oldest_part_of_oldest_session);
  RUN_TEST(test_empty_old_session_first);
  RUN_TEST(test_old_parts_of_current_session);
  RUN_TEST(test_current_part_is_never_deleted);
  RUN_TEST(test_current_session_without_parts_is_kept);
  RUN_TEST(test_no_sessions_above_quota_is_stuck);
  RUN_TEST(test_repeated_calls_free_in_time_order);
  RUN_TEST(test_large_flash_no_overflow);
  return UNITY_END();
}
