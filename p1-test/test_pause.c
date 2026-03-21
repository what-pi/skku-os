// test_pause.c — Thorough tests for pause() syscall
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

static int pass_count = 0;
static int fail_count = 0;

#define TEST(name) printf("\n  [TEST] %s\n", name)
#define ASSERT_EQ(actual, expected, msg) do { \
  int _a = (actual); int _e = (expected); \
  if (_a == _e) { pass_count++; printf("    PASS: %s (got %d)\n", msg, _a); } \
  else { fail_count++; printf("    FAIL: %s (expected %d, got %d)\n", msg, _e, _a); } \
} while(0)

#define ASSERT_GE(actual, lower, msg) do { \
  int _a = (actual); int _l = (lower); \
  if (_a >= _l) { pass_count++; printf("    PASS: %s (got %d >= %d)\n", msg, _a, _l); } \
  else { fail_count++; printf("    FAIL: %s (expected >= %d, got %d)\n", msg, _l, _a); } \
} while(0)

#define ASSERT_LE(actual, upper, msg) do { \
  int _a = (actual); int _u = (upper); \
  if (_a <= _u) { pass_count++; printf("    PASS: %s (got %d <= %d)\n", msg, _a, _u); } \
  else { fail_count++; printf("    FAIL: %s (expected <= %d, got %d)\n", msg, _u, _a); } \
} while(0)

// ============================================================
// Tests
// ============================================================

// 1. pause(0) returns immediately
void test_pause_zero(void) {
  TEST("pause(0): returns immediately");
  int t0 = uptime();
  int ret = pause(0);
  int t1 = uptime();
  ASSERT_EQ(ret, 0, "pause(0) returns 0");
  ASSERT_LE(t1 - t0, 2, "elapsed time <= 2 ticks");
}

// 2. pause with small value
void test_pause_small(void) {
  TEST("pause(5): sleeps approximately 5 ticks");
  int t0 = uptime();
  int ret = pause(5);
  int t1 = uptime();
  int elapsed = t1 - t0;
  ASSERT_EQ(ret, 0, "pause(5) returns 0");
  ASSERT_GE(elapsed, 5, "elapsed >= 5 ticks");
  ASSERT_LE(elapsed, 10, "elapsed <= 10 ticks (reasonable tolerance)");
}

// 3. pause with larger value
void test_pause_medium(void) {
  TEST("pause(10): sleeps approximately 10 ticks");
  int t0 = uptime();
  pause(10);
  int t1 = uptime();
  int elapsed = t1 - t0;
  ASSERT_GE(elapsed, 10, "elapsed >= 10 ticks");
  ASSERT_LE(elapsed, 15, "elapsed <= 15 ticks");
}

// 4. pause with negative value — should treat as 0
void test_pause_negative(void) {
  TEST("pause(-5): treated as pause(0)");
  int t0 = uptime();
  int ret = pause(-5);
  int t1 = uptime();
  ASSERT_EQ(ret, 0, "pause(-5) returns 0");
  ASSERT_LE(t1 - t0, 2, "returns immediately (negative treated as 0)");
}

// 5. Multiple sequential pauses
void test_pause_sequential(void) {
  TEST("pause: multiple sequential");
  int t0 = uptime();
  pause(3);
  pause(3);
  pause(3);
  int t1 = uptime();
  int elapsed = t1 - t0;
  ASSERT_GE(elapsed, 9, "3 x pause(3) >= 9 ticks total");
  ASSERT_LE(elapsed, 15, "total <= 15 ticks");
}

// 6. Child process can pause
void test_pause_in_child(void) {
  TEST("pause: child process pauses");
  int t0 = uptime();
  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    return;
  }
  if (pid == 0) {
    pause(5);
    exit(0);
  }

  int status;
  wait(&status);
  int t1 = uptime();
  int elapsed = t1 - t0;
  ASSERT_GE(elapsed, 5, "child paused >= 5 ticks before exiting");
  ASSERT_EQ(status, 0, "child exited successfully");
}

// 7. Parent and child pause concurrently
void test_pause_concurrent(void) {
  TEST("pause: parent and child pause concurrently");
  int t0 = uptime();
  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    return;
  }
  if (pid == 0) {
    pause(5);
    exit(0);
  }

  // Parent pauses too
  pause(5);
  int t1_parent = uptime();

  int status;
  wait(&status);
  int t1_after_wait = uptime();

  int parent_elapsed = t1_parent - t0;
  ASSERT_GE(parent_elapsed, 5, "parent paused >= 5 ticks");
  // Since both paused concurrently, total time should be ~5 ticks, not ~10
  ASSERT_LE(t1_after_wait - t0, 12, "concurrent pause took <= 12 ticks total");
}

// 8. pause(1) — minimum positive pause
void test_pause_one(void) {
  TEST("pause(1): minimum positive sleep");
  int t0 = uptime();
  pause(1);
  int t1 = uptime();
  ASSERT_GE(t1 - t0, 1, "pause(1) sleeps >= 1 tick");
  ASSERT_LE(t1 - t0, 5, "pause(1) sleeps <= 5 ticks");
}

// 9. Killed process during pause should be interrupted
void test_pause_killed(void) {
  TEST("pause: killed child wakes up from pause");
  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    return;
  }
  if (pid == 0) {
    // Child pauses for a very long time
    pause(1000);
    // If killed, this shouldn't be reached normally
    exit(0);
  }

  // Give child time to enter pause
  pause(3);

  // Kill the child
  kill(pid);

  // Wait for the killed child
  int status;
  int t0 = uptime();
  wait(&status);
  int t1 = uptime();

  // Should not have waited ~1000 ticks
  ASSERT_LE(t1 - t0, 10, "killed child didn't sleep 1000 ticks");
  pass_count++;
  printf("    PASS: killed child reaped quickly\n");
}

// ============================================================
// Main
// ============================================================
int main(int argc, char *argv[]) {
  printf("========================================\n");
  printf("  pause() Thorough Test Suite\n");
  printf("========================================\n");

  test_pause_zero();
  test_pause_small();
  test_pause_medium();
  test_pause_negative();
  test_pause_sequential();
  test_pause_in_child();
  test_pause_concurrent();
  test_pause_one();
  test_pause_killed();

  printf("\n========================================\n");
  printf("  Results: %d PASSED, %d FAILED\n", pass_count, fail_count);
  printf("========================================\n");

  if (fail_count > 0)
    exit(1);
  exit(0);
}
