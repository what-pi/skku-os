// test_setnice.c — Thorough tests for setnice() syscall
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

// 1. setnice to valid boundary values (0 and 39)
void test_setnice_boundary_valid(void) {
  TEST("setnice: boundary values 0 and 39");
  int pid = getpid();
  int old_nice = getnice(pid);

  int ret;
  ret = setnice(pid, 0);
  ASSERT_EQ(ret, 0, "setnice(self, 0) succeeds");
  ASSERT_EQ(getnice(pid), 0, "nice is now 0");

  ret = setnice(pid, 39);
  ASSERT_EQ(ret, 0, "setnice(self, 39) succeeds");
  ASSERT_EQ(getnice(pid), 39, "nice is now 39");

  setnice(pid, old_nice);
}

// 2. setnice with invalid boundary values (-1 and 40)
void test_setnice_boundary_invalid(void) {
  TEST("setnice: invalid boundary values -1 and 40");
  int pid = getpid();
  int old_nice = getnice(pid);

  int ret;
  ret = setnice(pid, -1);
  ASSERT_EQ(ret, -1, "setnice(self, -1) fails");
  ASSERT_EQ(getnice(pid), old_nice, "nice unchanged after invalid setnice(-1)");

  ret = setnice(pid, 40);
  ASSERT_EQ(ret, -1, "setnice(self, 40) fails");
  ASSERT_EQ(getnice(pid), old_nice, "nice unchanged after invalid setnice(40)");
}

// 3. setnice with extreme invalid values
void test_setnice_extreme_invalid(void) {
  TEST("setnice: extreme invalid values");
  int pid = getpid();
  int old_nice = getnice(pid);

  ASSERT_EQ(setnice(pid, -100), -1, "setnice(self, -100) fails");
  ASSERT_EQ(setnice(pid, 100), -1, "setnice(self, 100) fails");
  ASSERT_EQ(setnice(pid, 1000), -1, "setnice(self, 1000) fails");
  ASSERT_EQ(getnice(pid), old_nice, "nice unchanged after extreme invalids");
}

// 4. setnice on non-existent pid
void test_setnice_nonexistent_pid(void) {
  TEST("setnice: non-existent pid returns -1");
  int ret = setnice(9999, 10);
  ASSERT_EQ(ret, -1, "setnice(9999, 10) fails");
}

// 5. setnice on pid 0
void test_setnice_pid_zero(void) {
  TEST("setnice: pid 0 returns -1");
  int ret = setnice(0, 10);
  ASSERT_EQ(ret, -1, "setnice(0, 10) fails");
}

// 6. setnice on negative pid
void test_setnice_negative_pid(void) {
  TEST("setnice: negative pid returns -1");
  ASSERT_EQ(setnice(-1, 10), -1, "setnice(-1, 10) fails");
  ASSERT_EQ(setnice(-100, 10), -1, "setnice(-100, 10) fails");
}

// 7. setnice to every valid value (0..39)
void test_setnice_all_valid_values(void) {
  TEST("setnice: iterate all valid values 0..39");
  int pid = getpid();
  int old_nice = getnice(pid);
  int all_pass = 1;

  for (int v = 0; v <= 39; v++) {
    int ret = setnice(pid, v);
    int got = getnice(pid);
    if (ret != 0 || got != v) {
      printf("    FAIL: setnice(%d) ret=%d, getnice=%d\n", v, ret, got);
      all_pass = 0;
      fail_count++;
      break;
    }
  }
  if (all_pass) {
    pass_count++;
    printf("    PASS: all values 0..39 set and verified\n");
  }

  setnice(pid, old_nice);
}

// 8. Parent sets child's nice value
void test_setnice_parent_sets_child(void) {
  TEST("setnice: parent sets child's nice");
  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    return;
  }
  if (pid == 0) {
    // child: spin for a bit
    pause(30);
    exit(0);
  } else {
    int ret = setnice(pid, 5);
    ASSERT_EQ(ret, 0, "parent setnice(child, 5) succeeds");
    ASSERT_EQ(getnice(pid), 5, "child nice is now 5");

    ret = setnice(pid, 35);
    ASSERT_EQ(ret, 0, "parent setnice(child, 35) succeeds");
    ASSERT_EQ(getnice(pid), 35, "child nice is now 35");

    int status;
    wait(&status);
  }
}

// 9. setnice then fork — child gets default 20, not parent's modified value
void test_setnice_fork_inherits_default(void) {
  TEST("setnice: child inherits default 20 (not parent's modified nice)");
  int pid = getpid();
  int old_nice = getnice(pid);

  setnice(pid, 5);
  ASSERT_EQ(getnice(pid), 5, "parent nice set to 5");

  int cpid = fork();
  if (cpid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    setnice(pid, old_nice);
    return;
  }
  if (cpid == 0) {
    // Child's nice should be inherited from parent at fork time.
    // allocproc sets nice=20, BUT fork copies trapframe (not nice directly).
    // Actually, kfork calls allocproc which sets nice=20 for the new proc.
    // So child should have nice=20, NOT 5.
    // Wait, let me re-check: allocproc sets p->nice = 20;
    // kfork doesn't copy p->nice from parent.
    // So child always gets nice = 20.
    int my_nice = getnice(getpid());
    if (my_nice == 20)
      printf("    PASS: child nice = 20 (default, not parent's 5)\n");
    else
      printf("    FAIL: child nice = %d (expected 20)\n", my_nice);
    exit(my_nice == 20 ? 0 : 1);
  } else {
    int status;
    wait(&status);
    ASSERT_EQ(status, 0, "child confirmed nice = 20");
    setnice(pid, old_nice);
  }
}

// 10. setnice idempotency — setting same value twice should work
void test_setnice_idempotent(void) {
  TEST("setnice: idempotent — set same value twice");
  int pid = getpid();
  int old_nice = getnice(pid);

  setnice(pid, 15);
  ASSERT_EQ(getnice(pid), 15, "first setnice(15)");
  int ret = setnice(pid, 15);
  ASSERT_EQ(ret, 0, "second setnice(15) succeeds");
  ASSERT_EQ(getnice(pid), 15, "still 15 after second set");

  setnice(pid, old_nice);
}

// 11. setnice on multiple children independently
void test_setnice_multiple_children(void) {
  TEST("setnice: set different nice on multiple children");
  int pids[3];
  int nices[] = {0, 20, 39};

  for (int i = 0; i < 3; i++) {
    pids[i] = fork();
    if (pids[i] < 0) {
      printf("    FAIL: fork %d failed\n", i);
      fail_count++;
      // cleanup
      for (int j = 0; j < i; j++) {
        kill(pids[j]);
        int s;
        wait(&s);
      }
      return;
    }
    if (pids[i] == 0) {
      pause(30);
      exit(0);
    }
  }

  for (int i = 0; i < 3; i++) {
    int ret = setnice(pids[i], nices[i]);
    ASSERT_EQ(ret, 0, "setnice on child succeeds");
  }

  for (int i = 0; i < 3; i++) {
    int n = getnice(pids[i]);
    ASSERT_EQ(n, nices[i], "child nice matches set value");
  }

  for (int i = 0; i < 3; i++) {
    int s;
    wait(&s);
  }
}

// ============================================================
// Main
// ============================================================
int main(int argc, char *argv[]) {
  printf("========================================\n");
  printf("  setnice() Thorough Test Suite\n");
  printf("========================================\n");

  test_setnice_boundary_valid();
  test_setnice_boundary_invalid();
  test_setnice_extreme_invalid();
  test_setnice_nonexistent_pid();
  test_setnice_pid_zero();
  test_setnice_negative_pid();
  test_setnice_all_valid_values();
  test_setnice_parent_sets_child();
  test_setnice_fork_inherits_default();
  test_setnice_idempotent();
  test_setnice_multiple_children();

  printf("\n========================================\n");
  printf("  Results: %d PASSED, %d FAILED\n", pass_count, fail_count);
  printf("========================================\n");

  if (fail_count > 0)
    exit(1);
  exit(0);
}
