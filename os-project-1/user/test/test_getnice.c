// test_getnice.c — Thorough tests for getnice() syscall
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// ============================================================
// Test helper macros
// ============================================================
static int pass_count = 0;
static int fail_count = 0;

#define TEST(name) printf("\n  [TEST] %s\n", name)
#define ASSERT_EQ(actual, expected, msg) do { \
  int _a = (actual); int _e = (expected); \
  if (_a == _e) { pass_count++; printf("    PASS: %s (got %d)\n", msg, _a); } \
  else { fail_count++; printf("    FAIL: %s (expected %d, got %d)\n", msg, _e, _a); } \
} while(0)

#define ASSERT_NEQ(actual, unexpected, msg) do { \
  int _a = (actual); int _u = (unexpected); \
  if (_a != _u) { pass_count++; printf("    PASS: %s (got %d, not %d)\n", msg, _a, _u); } \
  else { fail_count++; printf("    FAIL: %s (expected != %d, got %d)\n", msg, _u, _a); } \
} while(0)

#define ASSERT_GE(actual, lower, msg) do { \
  int _a = (actual); int _l = (lower); \
  if (_a >= _l) { pass_count++; printf("    PASS: %s (got %d >= %d)\n", msg, _a, _l); } \
  else { fail_count++; printf("    FAIL: %s (expected >= %d, got %d)\n", msg, _l, _a); } \
} while(0)

// ============================================================
// Tests
// ============================================================

// 1. Default nice value should be 20 for current process
void test_default_nice(void) {
  TEST("getnice: default nice value is 20");
  int pid = getpid();
  int nice = getnice(pid);
  ASSERT_EQ(nice, 20, "default nice of current process");
}

// 2. getnice on own pid should always succeed
void test_getnice_self(void) {
  TEST("getnice: self pid returns valid nice");
  int pid = getpid();
  int nice = getnice(pid);
  ASSERT_GE(nice, 0, "nice value is non-negative");
}

// 3. getnice on a non-existent pid should return -1
void test_getnice_nonexistent(void) {
  TEST("getnice: non-existent pid returns -1");
  // Use a very large pid that is unlikely to exist
  int nice = getnice(9999);
  ASSERT_EQ(nice, -1, "non-existent pid returns -1");
}

// 4. getnice on pid 0 should return -1 (pid 0 is never allocated)
void test_getnice_pid_zero(void) {
  TEST("getnice: pid 0 returns -1");
  int nice = getnice(0);
  ASSERT_EQ(nice, -1, "pid 0 returns -1");
}

// 5. getnice on negative pid should return -1
void test_getnice_negative_pid(void) {
  TEST("getnice: negative pid returns -1");
  int nice = getnice(-1);
  ASSERT_EQ(nice, -1, "pid -1 returns -1");

  nice = getnice(-100);
  ASSERT_EQ(nice, -1, "pid -100 returns -1");
}

// 6. Child process inherits default nice value (20)
void test_getnice_child_default(void) {
  TEST("getnice: child inherits default nice 20");
  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    return;
  }
  if (pid == 0) {
    // child
    int my_nice = getnice(getpid());
    if (my_nice == 20)
      printf("    PASS: child has default nice 20\n");
    else
      printf("    FAIL: child nice = %d, expected 20\n", my_nice);
    exit(my_nice == 20 ? 0 : 1);
  } else {
    // parent
    int status;
    wait(&status);
    ASSERT_EQ(status, 0, "child exited with success (nice was 20)");
  }
}

// 7. Parent can getnice on child's pid
void test_getnice_parent_reads_child(void) {
  TEST("getnice: parent reads child's nice value");
  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    return;
  }
  if (pid == 0) {
    // child: just sleep a bit then exit
    pause(10);
    exit(0);
  } else {
    // parent reads child's nice value
    int child_nice = getnice(pid);
    ASSERT_EQ(child_nice, 20, "parent reads child nice = 20");
    int status;
    wait(&status);
  }
}

// 8. getnice after setnice reflects the new value
void test_getnice_after_setnice(void) {
  TEST("getnice: reflects value after setnice");
  int pid = getpid();
  int old_nice = getnice(pid);

  int ret = setnice(pid, 10);
  ASSERT_EQ(ret, 0, "setnice(self, 10) succeeds");

  int new_nice = getnice(pid);
  ASSERT_EQ(new_nice, 10, "getnice returns 10 after setnice(10)");

  // restore
  setnice(pid, old_nice);
}

// 9. getnice on multiple children
void test_getnice_multiple_children(void) {
  TEST("getnice: multiple children all have default nice 20");
  int pids[3];
  for (int i = 0; i < 3; i++) {
    pids[i] = fork();
    if (pids[i] < 0) {
      printf("    FAIL: fork %d failed\n", i);
      fail_count++;
      return;
    }
    if (pids[i] == 0) {
      pause(20);
      exit(0);
    }
  }
  for (int i = 0; i < 3; i++) {
    int n = getnice(pids[i]);
    ASSERT_EQ(n, 20, "child nice is 20");
  }
  for (int i = 0; i < 3; i++) {
    int status;
    wait(&status);
  }
}

// 10. getnice on init process (pid=1) should return 20
void test_getnice_init(void) {
  TEST("getnice: init process (pid=1) nice value");
  int nice = getnice(1);
  ASSERT_EQ(nice, 20, "init process nice = 20");
}

// ============================================================
// Main
// ============================================================
int main(int argc, char *argv[]) {
  printf("========================================\n");
  printf("  getnice() Thorough Test Suite\n");
  printf("========================================\n");

  test_default_nice();
  test_getnice_self();
  test_getnice_nonexistent();
  test_getnice_pid_zero();
  test_getnice_negative_pid();
  test_getnice_child_default();
  test_getnice_parent_reads_child();
  test_getnice_after_setnice();
  test_getnice_multiple_children();
  test_getnice_init();

  printf("\n========================================\n");
  printf("  Results: %d PASSED, %d FAILED\n", pass_count, fail_count);
  printf("========================================\n");

  if (fail_count > 0)
    exit(1);
  exit(0);
}
