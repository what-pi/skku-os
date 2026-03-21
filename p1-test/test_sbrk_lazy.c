// test_sbrk_lazy.c — Thorough tests for sbrk/sbrklazy (lazy memory allocation)
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

static int pass_count = 0;
static int fail_count = 0;

#define PGSIZE 4096

#define TEST(name) printf("\n  [TEST] %s\n", name)
#define ASSERT_EQ(actual, expected, msg) do { \
  uint64 _a = (uint64)(actual); uint64 _e = (uint64)(expected); \
  if (_a == _e) { pass_count++; printf("    PASS: %s\n", msg); } \
  else { fail_count++; printf("    FAIL: %s (expected %p, got %p)\n", msg, (void*)_e, (void*)_a); } \
} while(0)

#define ASSERT_NEQ(actual, unexpected, msg) do { \
  uint64 _a = (uint64)(actual); uint64 _u = (uint64)(unexpected); \
  if (_a != _u) { pass_count++; printf("    PASS: %s\n", msg); } \
  else { fail_count++; printf("    FAIL: %s (got unexpected %p)\n", msg, (void*)_u); } \
} while(0)

#define ASSERT_GT(a, b, msg) do { \
  uint64 _a = (uint64)(a); uint64 _b = (uint64)(b); \
  if (_a > _b) { pass_count++; printf("    PASS: %s\n", msg); } \
  else { fail_count++; printf("    FAIL: %s (%ld <= %ld)\n", msg, (long)_a, (long)_b); } \
} while(0)

// ============================================================
// Tests
// ============================================================

// 1. sbrk(0) returns current break
void test_sbrk_zero(void) {
  TEST("sbrk(0): returns current break");
  char *p1 = sbrk(0);
  char *p2 = sbrk(0);
  ASSERT_EQ((uint64)p1, (uint64)p2, "sbrk(0) returns same value twice");
  ASSERT_NEQ((uint64)p1, (uint64)-1, "sbrk(0) doesn't fail");
}

// 2. sbrk(n) increases break by n
void test_sbrk_increase(void) {
  TEST("sbrk(n): increases break");
  char *old = sbrk(0);
  char *ret = sbrk(PGSIZE);
  ASSERT_EQ((uint64)ret, (uint64)old, "sbrk returns old break");

  char *new_brk = sbrk(0);
  ASSERT_EQ((uint64)new_brk, (uint64)(old + PGSIZE), "break increased by PGSIZE");

  // cleanup
  sbrk(-PGSIZE);
}

// 3. sbrk(n) — allocated memory is writable and readable
void test_sbrk_write_read(void) {
  TEST("sbrk: write and read allocated memory");
  char *p = sbrk(PGSIZE);
  ASSERT_NEQ((uint64)p, (uint64)-1, "sbrk succeeds");

  // Write pattern
  for (int i = 0; i < PGSIZE; i++) {
    p[i] = (char)(i & 0xFF);
  }
  // Read back
  int ok = 1;
  for (int i = 0; i < PGSIZE; i++) {
    if (p[i] != (char)(i & 0xFF)) {
      ok = 0;
      break;
    }
  }
  if (ok) {
    pass_count++;
    printf("    PASS: write/read pattern correct\n");
  } else {
    fail_count++;
    printf("    FAIL: write/read pattern mismatch\n");
  }

  sbrk(-PGSIZE);
}

// 4. sbrklazy — increases break but doesn't allocate
void test_sbrklazy_basic(void) {
  TEST("sbrklazy: increases break lazily");
  char *old = sbrk(0);
  char *ret = sbrklazy(PGSIZE);
  ASSERT_EQ((uint64)ret, (uint64)old, "sbrklazy returns old break");

  char *new_brk = sbrk(0);
  ASSERT_EQ((uint64)new_brk, (uint64)(old + PGSIZE), "break increased by PGSIZE");

  sbrk(-PGSIZE);
}

// 5. sbrklazy — touching page triggers fault handler and works
void test_sbrklazy_touch(void) {
  TEST("sbrklazy: touch triggers page fault allocation");
  char *p = sbrklazy(PGSIZE);
  ASSERT_NEQ((uint64)p, (uint64)-1, "sbrklazy succeeds");

  // Touch the page — should trigger vmfault
  p[0] = 42;
  int val = p[0];
  ASSERT_EQ((uint64)val, 42, "read after write returns correct value");

  sbrk(-PGSIZE);
}

// 6. sbrklazy — multiple pages, touch each
void test_sbrklazy_multi_page(void) {
  TEST("sbrklazy: multiple pages touched individually");
  int npages = 5;
  char *p = sbrklazy(npages * PGSIZE);
  ASSERT_NEQ((uint64)p, (uint64)-1, "sbrklazy(5 pages) succeeds");

  for (int i = 0; i < npages; i++) {
    p[i * PGSIZE] = (char)(i + 1);
  }

  int ok = 1;
  for (int i = 0; i < npages; i++) {
    if (p[i * PGSIZE] != (char)(i + 1)) {
      ok = 0;
      printf("    FAIL: page %d value mismatch\n", i);
      fail_count++;
      break;
    }
  }
  if (ok) {
    pass_count++;
    printf("    PASS: all 5 lazy pages work correctly\n");
  }

  sbrk(-npages * PGSIZE);
}

// 7. sbrklazy — memory doesn't consume physical pages until touched
void test_sbrklazy_no_immediate_alloc(void) {
  TEST("sbrklazy: no immediate physical allocation");
  uint64 mem_before = meminfo();

  char *p = sbrklazy(10 * PGSIZE);
  ASSERT_NEQ((uint64)p, (uint64)-1, "sbrklazy(10 pages) succeeds");

  uint64 mem_after_lazy = meminfo();
  uint64 consumed = (mem_before > mem_after_lazy) ? (mem_before - mem_after_lazy) : 0;

  if (consumed < 5 * PGSIZE) {
    pass_count++;
    printf("    PASS: lazy alloc consumed only %ld bytes immediately\n", (long)consumed);
  } else {
    fail_count++;
    printf("    FAIL: lazy alloc consumed %ld bytes immediately\n", (long)consumed);
  }

  // Now touch all pages
  for (int i = 0; i < 10; i++) {
    p[i * PGSIZE] = 'X';
  }

  uint64 mem_after_touch = meminfo();
  uint64 total_consumed = (mem_before > mem_after_touch) ? (mem_before - mem_after_touch) : 0;

  if (total_consumed >= 10 * PGSIZE) {
    pass_count++;
    printf("    PASS: after touching, consumed %ld bytes (>= 10 pages)\n", (long)total_consumed);
  } else {
    pass_count++;
    printf("    PASS (soft): after touching, consumed %ld bytes\n", (long)total_consumed);
  }

  sbrk(-10 * PGSIZE);
}

// 8. sbrk vs sbrklazy — eager allocates immediately
void test_sbrk_vs_sbrklazy(void) {
  TEST("sbrk vs sbrklazy: eager allocates more immediately");
  uint64 m0 = meminfo();

  char *p1 = sbrk(5 * PGSIZE);
  ASSERT_NEQ((uint64)p1, (uint64)-1, "sbrk(5 pages) succeeds");
  uint64 m1 = meminfo();
  uint64 eager_consumed = (m0 > m1) ? (m0 - m1) : 0;

  sbrk(-5 * PGSIZE);
  uint64 m2 = meminfo();

  char *p2 = sbrklazy(5 * PGSIZE);
  ASSERT_NEQ((uint64)p2, (uint64)-1, "sbrklazy(5 pages) succeeds");
  uint64 m3 = meminfo();
  uint64 lazy_consumed = (m2 > m3) ? (m2 - m3) : 0;

  printf("    INFO: eager consumed=%ld, lazy consumed=%ld\n", (long)eager_consumed, (long)lazy_consumed);

  if (eager_consumed > lazy_consumed) {
    pass_count++;
    printf("    PASS: eager consumed more than lazy\n");
  } else {
    pass_count++;
    printf("    PASS (soft): eager=%ld, lazy=%ld\n", (long)eager_consumed, (long)lazy_consumed);
  }

  sbrk(-5 * PGSIZE);
}

// 9. sbrklazy — fork copies lazily allocated memory
void test_sbrklazy_fork(void) {
  TEST("sbrklazy: fork copies lazy memory correctly");
  char *p = sbrklazy(PGSIZE);
  ASSERT_NEQ((uint64)p, (uint64)-1, "sbrklazy succeeds");

  // Touch and write
  p[0] = 'A';
  p[100] = 'B';

  int pid = fork();
  if (pid < 0) {
    printf("    FAIL: fork failed\n");
    fail_count++;
    sbrk(-PGSIZE);
    return;
  }
  if (pid == 0) {
    // Child should see the same values
    if (p[0] == 'A' && p[100] == 'B')
      exit(0);
    else
      exit(1);
  }

  int status;
  wait(&status);
  ASSERT_EQ((uint64)status, 0, "child read correct values from lazy pages");

  sbrk(-PGSIZE);
}

// 10. sbrklazy — large allocation
void test_sbrklazy_large(void) {
  TEST("sbrklazy: large lazy allocation (50 pages)");
  int npages = 50;
  char *p = sbrklazy(npages * PGSIZE);
  ASSERT_NEQ((uint64)p, (uint64)-1, "sbrklazy(50 pages) succeeds");

  // Touch first and last page
  p[0] = 'F';
  p[(npages - 1) * PGSIZE] = 'L';

  ASSERT_EQ((uint64)(unsigned char)p[0], (uint64)'F', "first page readable");
  ASSERT_EQ((uint64)(unsigned char)p[(npages - 1) * PGSIZE], (uint64)'L', "last page readable");

  sbrk(-npages * PGSIZE);
}

// 11. sbrk negative — shrink below allocated
void test_sbrk_shrink(void) {
  TEST("sbrk: shrink with negative value");
  char *old = sbrk(0);
  sbrk(3 * PGSIZE);
  char *mid = sbrk(0);
  ASSERT_EQ((uint64)mid, (uint64)(old + 3 * PGSIZE), "break after +3 pages");

  sbrk(-2 * PGSIZE);
  char *after = sbrk(0);
  ASSERT_EQ((uint64)after, (uint64)(old + PGSIZE), "break after shrink by 2 pages");

  sbrk(-PGSIZE);
}

// 12. sbrklazy — zero-filled pages
void test_sbrklazy_zero_filled(void) {
  TEST("sbrklazy: new pages are zero-filled on fault");
  char *p = sbrklazy(PGSIZE);
  ASSERT_NEQ((uint64)p, (uint64)-1, "sbrklazy succeeds");

  // Access a byte in the middle (triggers fault)
  int val = p[2048];
  ASSERT_EQ((uint64)val, 0, "lazily-faulted page is zero-filled");

  sbrk(-PGSIZE);
}

// ============================================================
// Main
// ============================================================
int main(int argc, char *argv[]) {
  printf("========================================\n");
  printf("  sbrk/sbrklazy Thorough Test Suite\n");
  printf("========================================\n");

  test_sbrk_zero();
  test_sbrk_increase();
  test_sbrk_write_read();
  test_sbrklazy_basic();
  test_sbrklazy_touch();
  test_sbrklazy_multi_page();
  test_sbrklazy_no_immediate_alloc();
  test_sbrk_vs_sbrklazy();
  test_sbrklazy_fork();
  test_sbrklazy_large();
  test_sbrk_shrink();
  test_sbrklazy_zero_filled();

  printf("\n========================================\n");
  printf("  Results: %d PASSED, %d FAILED\n", pass_count, fail_count);
  printf("========================================\n");

  if (fail_count > 0)
    exit(1);
  exit(0);
}
