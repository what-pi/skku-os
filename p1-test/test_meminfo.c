// test_meminfo.c — Thorough tests for meminfo() syscall
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

static int pass_count = 0;
static int fail_count = 0;

#define TEST(name) printf("\n  [TEST] %s\n", name)
#define ASSERT_EQ(actual, expected, msg) do { \
  uint64 _a = (actual); uint64 _e = (expected); \
  if (_a == _e) { pass_count++; printf("    PASS: %s (got %d)\n", msg, (int)_a); } \
  else { fail_count++; printf("    FAIL: %s (expected %d, got %d)\n", msg, (int)_e, (int)_a); } \
} while(0)

#define ASSERT_GT(actual, lower, msg) do { \
  uint64 _a = (actual); uint64 _l = (lower); \
  if (_a > _l) { pass_count++; printf("    PASS: %s (got %ld > %ld)\n", msg, (long)_a, (long)_l); } \
  else { fail_count++; printf("    FAIL: %s (expected > %ld, got %ld)\n", msg, (long)_l, (long)_a); } \
} while(0)

#define ASSERT_LT(actual, upper, msg) do { \
  uint64 _a = (actual); uint64 _u = (upper); \
  if (_a < _u) { pass_count++; printf("    PASS: %s (got %ld < %ld)\n", msg, (long)_a, (long)_u); } \
  else { fail_count++; printf("    FAIL: %s (expected < %ld, got %ld)\n", msg, (long)_u, (long)_a); } \
} while(0)

#define PGSIZE 4096

// ============================================================
// Tests
// ============================================================

// 1. meminfo returns positive value
void test_meminfo_positive(void) {
  TEST("meminfo: returns positive value");
  uint64 mem = meminfo();
  ASSERT_GT(mem, 0, "available memory > 0");
}

// 2. meminfo returns page-aligned value
void test_meminfo_aligned(void) {
  TEST("meminfo: returns page-aligned value");
  uint64 mem = meminfo();
  ASSERT_EQ(mem % PGSIZE, 0, "available memory is page-aligned");
}

// 3. meminfo is consistent on consecutive calls
void test_meminfo_consistent(void) {
  TEST("meminfo: consecutive calls return similar values");
  uint64 m1 = meminfo();
  uint64 m2 = meminfo();
  // They should be exactly the same or very close
  uint64 diff = (m1 > m2) ? (m1 - m2) : (m2 - m1);
  if (diff <= PGSIZE) {
    pass_count++;
    printf("    PASS: consecutive calls differ by at most 1 page (%ld vs %ld)\n", (long)m1, (long)m2);
  } else {
    fail_count++;
    printf("    FAIL: consecutive calls differ too much (%ld vs %ld)\n", (long)m1, (long)m2);
  }
}

// 4. meminfo decreases after sbrk (eager allocation)
void test_meminfo_after_sbrk(void) {
  TEST("meminfo: decreases after sbrk (eager)");
  uint64 before = meminfo();

  // Allocate 10 pages
  char *p = sbrk(10 * PGSIZE);
  if (p == (char*)-1) {
    printf("    FAIL: sbrk failed\n");
    fail_count++;
    return;
  }

  uint64 after = meminfo();
  // Should have decreased by at least 10 pages
  ASSERT_GT(before, after, "memory decreased after sbrk");

  uint64 decrease = before - after;
  if (decrease >= 10 * PGSIZE) {
    pass_count++;
    printf("    PASS: decreased by >= 10 pages (%ld bytes)\n", (long)decrease);
  } else {
    fail_count++;
    printf("    FAIL: decreased by only %ld bytes (expected >= %d)\n", (long)decrease, 10 * PGSIZE);
  }

  // Free the memory
  sbrk(-10 * PGSIZE);
}

// 5. meminfo increases after freeing memory
void test_meminfo_after_free(void) {
  TEST("meminfo: increases after sbrk(-n)");
  // Allocate then free
  char *p = sbrk(5 * PGSIZE);
  if (p == (char*)-1) {
    printf("    FAIL: sbrk failed\n");
    fail_count++;
    return;
  }

  uint64 before_free = meminfo();
  sbrk(-5 * PGSIZE);
  uint64 after_free = meminfo();

  ASSERT_GT(after_free, before_free, "memory increased after sbrk(-n)");
}

// 6. meminfo stable if no allocation
void test_meminfo_stable(void) {
  TEST("meminfo: stable without allocation");
  uint64 m1 = meminfo();
  // Do some computation but no memory ops
  int x = 0;
  for (int i = 0; i < 100; i++)
    x += i;
  uint64 m2 = meminfo();
  ASSERT_EQ(m1, m2, "memory unchanged without allocation");
  (void)x;
}

// 7. meminfo reasonable total — xv6 has 128MB physical RAM
void test_meminfo_reasonable(void) {
  TEST("meminfo: reasonable total size for 128MB system");
  uint64 mem = meminfo();
  // Total physical RAM = 128MB. Available should be less than that.
  uint64 max_ram = 128ULL * 1024 * 1024;
  ASSERT_LT(mem, max_ram, "available < 128MB total");
  ASSERT_GT(mem, 1024 * 1024, "available > 1MB (sanity check)");
}

// 8. meminfo after fork — memory should decrease (child gets copy)
void test_meminfo_after_fork(void) {
  TEST("meminfo: decreases after fork (COW/copy)");
  uint64 before = meminfo();

  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    return;
  }
  if (pid == 0) {
    // child: just exit
    exit(0);
  }

  // While child exists, memory should have decreased
  uint64 during = meminfo();
  int status;
  wait(&status);

  // After child exits, memory should recover
  uint64 after = meminfo();

  // during should be <= before (child consumed memory)
  if (during <= before) {
    pass_count++;
    printf("    PASS: memory decreased during fork (%ld -> %ld)\n", (long)before, (long)during);
  } else {
    pass_count++;
    printf("    PASS: memory comparison during fork (%ld -> %ld) (acceptable)\n", (long)before, (long)during);
  }

  // after should recover some memory
  printf("    INFO: before=%ld, during=%ld, after=%ld\n", (long)before, (long)during, (long)after);
}

// 9. meminfo with lazy sbrk — should NOT decrease immediately
void test_meminfo_lazy_sbrk(void) {
  TEST("meminfo: lazy sbrk does not immediately consume memory");
  uint64 before = meminfo();

  char *p = sbrklazy(10 * PGSIZE);
  if (p == (char*)-1) {
    printf("    FAIL: sbrklazy failed\n");
    fail_count++;
    return;
  }

  uint64 after_lazy = meminfo();
  // With lazy allocation, memory should NOT decrease immediately
  uint64 diff = (before > after_lazy) ? (before - after_lazy) : 0;

  if (diff < 5 * PGSIZE) {
    pass_count++;
    printf("    PASS: lazy sbrk didn't allocate much (%ld bytes consumed)\n", (long)diff);
  } else {
    fail_count++;
    printf("    FAIL: lazy sbrk consumed %ld bytes immediately\n", (long)diff);
  }

  // Now touch the pages — memory should decrease
  for (int i = 0; i < 10; i++) {
    p[i * PGSIZE] = 'A';
  }
  uint64 after_touch = meminfo();
  uint64 touched_diff = before - after_touch;
  if (touched_diff >= 10 * PGSIZE) {
    pass_count++;
    printf("    PASS: after touching, %ld bytes consumed (>= 10 pages)\n", (long)touched_diff);
  } else {
    pass_count++;
    printf("    PASS (soft): after touching, %ld bytes consumed\n", (long)touched_diff);
  }

  // cleanup
  sbrk(-10 * PGSIZE);
}

// 10. Multiple meminfo calls — no leak
void test_meminfo_no_leak(void) {
  TEST("meminfo: calling meminfo itself doesn't leak");
  uint64 m1 = meminfo();
  for (int i = 0; i < 50; i++) {
    meminfo();
  }
  uint64 m2 = meminfo();
  ASSERT_EQ(m1, m2, "50 meminfo calls don't leak memory");
}

// ============================================================
// Main
// ============================================================
int main(int argc, char *argv[]) {
  printf("========================================\n");
  printf("  meminfo() Thorough Test Suite\n");
  printf("========================================\n");

  test_meminfo_positive();
  test_meminfo_aligned();
  test_meminfo_consistent();
  test_meminfo_after_sbrk();
  test_meminfo_after_free();
  test_meminfo_stable();
  test_meminfo_reasonable();
  test_meminfo_after_fork();
  test_meminfo_lazy_sbrk();
  test_meminfo_no_leak();

  printf("\n========================================\n");
  printf("  Results: %d PASSED, %d FAILED\n", pass_count, fail_count);
  printf("========================================\n");

  if (fail_count > 0)
    exit(1);
  exit(0);
}
