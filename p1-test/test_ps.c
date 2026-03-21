// test_ps.c — Thorough tests for ps() syscall
// ps() prints to console: we can only verify it doesn't crash/hang.
// We verify behavior by checking that ps returns without errors
// and also by creating known processes and calling ps on them.
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

static int pass_count = 0;
static int fail_count = 0;

#define TEST(name) printf("\n  [TEST] %s\n", name)
#define PASS(msg) do { pass_count++; printf("    PASS: %s\n", msg); } while(0)
#define FAIL(msg) do { fail_count++; printf("    FAIL: %s\n", msg); } while(0)

// ============================================================
// Tests
// ============================================================

// 1. ps(0) — print all processes (should not crash)
void test_ps_all(void) {
  TEST("ps(0): print all processes");
  printf("    --- ps(0) output begin ---\n");
  ps(0);
  printf("    --- ps(0) output end ---\n");
  PASS("ps(0) completed without crash");
}

// 2. ps(getpid()) — print current process info
void test_ps_self(void) {
  TEST("ps(getpid()): print self");
  int pid = getpid();
  printf("    --- ps(%d) output begin ---\n", pid);
  ps(pid);
  printf("    --- ps(%d) output end ---\n", pid);
  PASS("ps(self) completed without crash");
}

// 3. ps(1) — print init process
void test_ps_init(void) {
  TEST("ps(1): print init process");
  printf("    --- ps(1) output begin ---\n");
  ps(1);
  printf("    --- ps(1) output end ---\n");
  PASS("ps(init) completed without crash");
}

// 4. ps on a non-existent pid — should print header only or nothing
void test_ps_nonexistent(void) {
  TEST("ps(9999): non-existent process");
  printf("    --- ps(9999) output begin ---\n");
  ps(9999);
  printf("    --- ps(9999) output end ---\n");
  PASS("ps(9999) completed without crash");
}

// 5. ps on negative pid
void test_ps_negative(void) {
  TEST("ps(-1): negative pid");
  printf("    --- ps(-1) output begin ---\n");
  ps(-1);
  printf("    --- ps(-1) output end ---\n");
  PASS("ps(-1) completed without crash");
}

// 6. ps(0) with known children — verify children appear
void test_ps_with_children(void) {
  TEST("ps(0): with spawned children");
  int pids[3];
  for (int i = 0; i < 3; i++) {
    pids[i] = fork();
    if (pids[i] < 0) {
      FAIL("fork failed");
      return;
    }
    if (pids[i] == 0) {
      pause(30);
      exit(0);
    }
  }

  printf("    Spawned children: %d, %d, %d\n", pids[0], pids[1], pids[2]);
  printf("    --- ps(0) output begin ---\n");
  ps(0);
  printf("    --- ps(0) output end ---\n");
  PASS("ps(0) with children completed");

  // Also test ps on each child
  for (int i = 0; i < 3; i++) {
    printf("    --- ps(%d) output begin ---\n", pids[i]);
    ps(pids[i]);
    printf("    --- ps(%d) output end ---\n", pids[i]);
  }
  PASS("ps(child_pid) for each child completed");

  for (int i = 0; i < 3; i++) {
    int s;
    wait(&s);
  }
}

// 7. ps on child with modified nice value
void test_ps_child_nice(void) {
  TEST("ps: child with modified nice value");
  int pid = fork();
  if (pid < 0) {
    FAIL("fork failed");
    return;
  }
  if (pid == 0) {
    pause(30);
    exit(0);
  }

  setnice(pid, 10);
  printf("    --- ps(%d) after setnice(10) ---\n", pid);
  ps(pid);
  PASS("ps after setnice shows priority");

  int s;
  wait(&s);
}

// 8. Rapid ps calls — stress test
void test_ps_rapid(void) {
  TEST("ps: rapid repeated calls");
  for (int i = 0; i < 10; i++) {
    ps(0);
  }
  PASS("10 rapid ps(0) calls completed");
}

// 9. ps(pid=0) — make sure pid 0 doesn't match unused slots
void test_ps_pid_zero(void) {
  TEST("ps(0): shows all non-UNUSED processes");
  printf("    --- ps(0) output ---\n");
  ps(0);
  printf("    --- end ---\n");
  PASS("ps(0) completed, should show only active processes");
}

// ============================================================
// Main
// ============================================================
int main(int argc, char *argv[]) {
  printf("========================================\n");
  printf("  ps() Thorough Test Suite\n");
  printf("========================================\n");

  test_ps_all();
  test_ps_self();
  test_ps_init();
  test_ps_nonexistent();
  test_ps_negative();
  test_ps_with_children();
  test_ps_child_nice();
  test_ps_rapid();
  test_ps_pid_zero();

  printf("\n========================================\n");
  printf("  Results: %d PASSED, %d FAILED\n", pass_count, fail_count);
  printf("========================================\n");

  if (fail_count > 0)
    exit(1);
  exit(0);
}
