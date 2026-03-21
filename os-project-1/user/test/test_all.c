// test_all.c — Unified test runner for ALL Project 1 syscalls
// Runs all test suites sequentially: getnice, setnice, ps, meminfo, waitpid, pause, sbrklazy
// Each test is run in a child process to isolate failures.
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

static int total_suites = 0;
static int passed_suites = 0;
static int failed_suites = 0;

void run_test_suite(const char *name, const char *prog) {
  total_suites++;
  printf("\n################################################################\n");
  printf("  RUNNING: %s\n", name);
  printf("################################################################\n");

  int pid = fork();
  if (pid < 0) {
    printf("  FAILED to fork for %s\n", name);
    failed_suites++;
    return;
  }
  if (pid == 0) {
    char *argv[] = { (char *)prog, 0 };
    exec(argv[0], argv);
    printf("  FAILED to exec %s\n", prog);
    exit(1);
  }

  int status;
  wait(&status);
  if (status == 0) {
    passed_suites++;
    printf("\n  >>> %s: ALL PASSED <<<\n", name);
  } else {
    failed_suites++;
    printf("\n  >>> %s: SOME FAILED (exit=%d) <<<\n", name, status);
  }
}

int main(int argc, char *argv[]) {
  printf("\n");
  printf("================================================================\n");
  printf("  PROJECT 1 — COMPREHENSIVE TEST SUITE\n");
  printf("  Testing: getnice, setnice, ps, meminfo, waitpid, pause, sbrk\n");
  printf("================================================================\n");

  run_test_suite("getnice() tests",     "test_getnice");
  run_test_suite("setnice() tests",     "test_setnice");
  run_test_suite("ps() tests",          "test_ps");
  run_test_suite("meminfo() tests",     "test_meminfo");
  run_test_suite("waitpid() tests",     "test_waitpid");
  run_test_suite("pause() tests",       "test_pause");
  run_test_suite("sbrk/sbrklazy tests", "test_sbrk_lazy");

  printf("\n================================================================\n");
  printf("  FINAL RESULTS\n");
  printf("================================================================\n");
  printf("  Suites run:    %d\n", total_suites);
  printf("  Suites passed: %d\n", passed_suites);
  printf("  Suites failed: %d\n", failed_suites);
  printf("================================================================\n");

  if (failed_suites > 0) {
    printf("\n  SOME TESTS FAILED!\n\n");
    exit(1);
  }

  printf("\n  ALL TESTS PASSED!\n\n");
  exit(0);
}
