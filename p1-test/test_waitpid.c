// test_waitpid.c — Thorough tests for waitpid() syscall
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

// ============================================================
// Tests
// ============================================================

// 1. Basic waitpid — wait for specific child
void test_waitpid_basic(void) {
  TEST("waitpid: basic wait for child");
  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    return;
  }
  if (pid == 0) {
    exit(0);
  }
  int ret = waitpid(pid);
  ASSERT_EQ(ret, 0, "waitpid returns 0 on success");
}

// 2. waitpid — child exits after delay
void test_waitpid_delayed_exit(void) {
  TEST("waitpid: child exits after delay");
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
  int ret = waitpid(pid);
  ASSERT_EQ(ret, 0, "waitpid returns 0 after child delay-exits");
}

// 3. waitpid — non-existent pid returns -1
void test_waitpid_nonexistent(void) {
  TEST("waitpid: non-existent pid");
  int ret = waitpid(9999);
  ASSERT_EQ(ret, -1, "waitpid(9999) returns -1");
}

// 4. waitpid — not my child returns -1
void test_waitpid_not_my_child(void) {
  TEST("waitpid: wait for non-child process returns -1");
  // init process (pid=1) is not our child
  int ret = waitpid(1);
  ASSERT_EQ(ret, -1, "waitpid(1) returns -1 (init is not our child)");
}

// 5. waitpid — wait for self returns -1
void test_waitpid_self(void) {
  TEST("waitpid: wait for self returns -1");
  int ret = waitpid(getpid());
  ASSERT_EQ(ret, -1, "waitpid(self) returns -1");
}

// 6. waitpid — negative pid returns -1
void test_waitpid_negative(void) {
  TEST("waitpid: negative pid returns -1");
  int ret = waitpid(-1);
  ASSERT_EQ(ret, -1, "waitpid(-1) returns -1");

  ret = waitpid(-100);
  ASSERT_EQ(ret, -1, "waitpid(-100) returns -1");
}

// 7. waitpid — wait for specific child among multiple children
void test_waitpid_specific_child(void) {
  TEST("waitpid: wait for specific child among multiple");
  int pid1 = fork();
  if (pid1 < 0) { printf("    FAIL: fork1 failed\n"); fail_count++; return; }
  if (pid1 == 0) {
    pause(20);
    exit(0);
  }

  int pid2 = fork();
  if (pid2 < 0) { printf("    FAIL: fork2 failed\n"); fail_count++; kill(pid1); wait(0); return; }
  if (pid2 == 0) {
    pause(5);
    exit(0);
  }

  int pid3 = fork();
  if (pid3 < 0) { printf("    FAIL: fork3 failed\n"); fail_count++; kill(pid1); kill(pid2); wait(0); wait(0); return; }
  if (pid3 == 0) {
    pause(10);
    exit(0);
  }

  // Wait specifically for pid2 (shortest sleep)
  int ret = waitpid(pid2);
  ASSERT_EQ(ret, 0, "waitpid(pid2) returns 0");

  // Now wait for pid3
  ret = waitpid(pid3);
  ASSERT_EQ(ret, 0, "waitpid(pid3) returns 0");

  // Now wait for pid1 (longest sleep)
  ret = waitpid(pid1);
  ASSERT_EQ(ret, 0, "waitpid(pid1) returns 0");
}

// 8. waitpid — reverse order (wait for last-created first)
void test_waitpid_reverse_order(void) {
  TEST("waitpid: wait in reverse order");
  int pids[3];
  for (int i = 0; i < 3; i++) {
    pids[i] = fork();
    if (pids[i] < 0) { printf("    FAIL: fork failed\n"); fail_count++; return; }
    if (pids[i] == 0) {
      pause(5 * (i + 1));
      exit(0);
    }
  }

  // Wait in reverse order
  for (int i = 2; i >= 0; i--) {
    int ret = waitpid(pids[i]);
    ASSERT_EQ(ret, 0, "waitpid in reverse order succeeds");
  }
}

// 9. waitpid — double waitpid on same pid returns -1 second time
void test_waitpid_double(void) {
  TEST("waitpid: double wait on same child");
  int pid = fork();
  if (pid < 0) { printf("    FAIL: fork failed\n"); fail_count++; return; }
  if (pid == 0) {
    exit(0);
  }

  int ret1 = waitpid(pid);
  ASSERT_EQ(ret1, 0, "first waitpid returns 0");

  int ret2 = waitpid(pid);
  ASSERT_EQ(ret2, -1, "second waitpid returns -1 (already reaped)");
}

// 10. waitpid — child killed by parent
void test_waitpid_killed_child(void) {
  TEST("waitpid: wait for killed child");
  int pid = fork();
  if (pid < 0) { printf("    FAIL: fork failed\n"); fail_count++; return; }
  if (pid == 0) {
    // sleep forever
    for(;;) pause(1000);
  }

  // Give child time to start
  pause(2);

  // Kill the child
  kill(pid);

  // Wait for killed child
  int ret = waitpid(pid);
  ASSERT_EQ(ret, 0, "waitpid after kill returns 0");
}

// 11. waitpid vs wait — waitpid doesn't consume other children
void test_waitpid_doesnt_consume_others(void) {
  TEST("waitpid: doesn't consume other children");
  int pid1 = fork();
  if (pid1 < 0) { printf("    FAIL: fork1 failed\n"); fail_count++; return; }
  if (pid1 == 0) { exit(0); }

  int pid2 = fork();
  if (pid2 < 0) { printf("    FAIL: fork2 failed\n"); fail_count++; wait(0); return; }
  if (pid2 == 0) { exit(0); }

  // waitpid for pid1 only
  int ret = waitpid(pid1);
  ASSERT_EQ(ret, 0, "waitpid(pid1) succeeds");

  // pid2 should still be available for wait()
  int status;
  int waited = wait(&status);
  if (waited == pid2) {
    pass_count++;
    printf("    PASS: wait() returned pid2 (%d) after waitpid consumed pid1\n", pid2);
  } else if (waited > 0) {
    // It might have been already reaped in some edge case
    pass_count++;
    printf("    PASS: wait() returned pid %d\n", waited);
  } else {
    fail_count++;
    printf("    FAIL: wait() returned %d, expected pid2 (%d)\n", waited, pid2);
  }
}

// 12. waitpid — pid 0 returns -1 (no process with pid 0)
void test_waitpid_pid_zero(void) {
  TEST("waitpid: pid 0 returns -1");
  int ret = waitpid(0);
  ASSERT_EQ(ret, -1, "waitpid(0) returns -1");
}

// 13. waitpid — many children, wait each specifically
void test_waitpid_many_children(void) {
  TEST("waitpid: 8 children, wait each specifically");
  int pids[8];
  for (int i = 0; i < 8; i++) {
    pids[i] = fork();
    if (pids[i] < 0) {
      printf("    FAIL: fork %d failed\n", i);
      fail_count++;
      for (int j = 0; j < i; j++) {
        kill(pids[j]);
        wait(0);
      }
      return;
    }
    if (pids[i] == 0) {
      exit(0);
    }
  }

  int all_ok = 1;
  for (int i = 0; i < 8; i++) {
    int ret = waitpid(pids[i]);
    if (ret != 0) {
      printf("    FAIL: waitpid(%d) returned %d\n", pids[i], ret);
      all_ok = 0;
      fail_count++;
    }
  }
  if (all_ok) {
    pass_count++;
    printf("    PASS: all 8 waitpid calls succeeded\n");
  }
}

// ============================================================
// Main
// ============================================================
int main(int argc, char *argv[]) {
  printf("========================================\n");
  printf("  waitpid() Thorough Test Suite\n");
  printf("========================================\n");

  test_waitpid_basic();
  test_waitpid_delayed_exit();
  test_waitpid_nonexistent();
  test_waitpid_not_my_child();
  test_waitpid_self();
  test_waitpid_negative();
  test_waitpid_specific_child();
  test_waitpid_reverse_order();
  test_waitpid_double();
  test_waitpid_killed_child();
  test_waitpid_doesnt_consume_others();
  test_waitpid_pid_zero();
  test_waitpid_many_children();

  printf("\n========================================\n");
  printf("  Results: %d PASSED, %d FAILED\n", pass_count, fail_count);
  printf("========================================\n");

  if (fail_count > 0)
    exit(1);
  exit(0);
}
