#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// CPU-bound busy loop
void burn_cpu(int iterations) {
  volatile int x = 0;
  for (int i = 0; i < iterations; i++)
    for (int j = 0; j < 10000; j++)
      x += (i * j) % 97;
}

// ============================================================
// TEST 1: Fork Inheritance
//   - Child must inherit parent's vruntime and nice value
//   - Child must NOT inherit runtime (should be 0)
//   - Child gets default time slice
// ============================================================
void test1_fork_inherit() {
  printf("\n========================================\n");
  printf("TEST 1: Fork Inheritance\n");
  printf("========================================\n");

  int pid = getpid();
  setnice(pid, 10);

  // Run parent for a bit to accumulate vruntime
  burn_cpu(500);

  printf("[Before fork] Parent state:\n");
  ps(pid);

  int child = fork();
  if (child == 0) {
    // Child: should have parent's vruntime, nice=10, runtime=0
    printf("[Child] Immediately after fork:\n");
    ps(getpid());

    // Verify nice inheritance
    int cn = getnice(getpid());
    if (cn == 10)
      printf("  PASS: nice inherited (got %d)\n", cn);
    else
      printf("  FAIL: nice NOT inherited (expected 10, got %d)\n", cn);

    exit(0);
  }
  wait(0);

  // Reset parent nice
  setnice(pid, 20);
  printf("TEST 1 DONE\n");
}

// ============================================================
// TEST 2: Fairness - Runtime proportional to weight
//   nice=0 (weight=88761) vs nice=20 (weight=1024) vs nice=39 (weight=15)
//   Expected runtime ratio roughly 88761 : 1024 : 15
//   => nice=0 gets ~86x more CPU than nice=20
// ============================================================
void test2_fairness() {
  printf("\n========================================\n");
  printf("TEST 2: Fairness (3 processes, different nice)\n");
  printf("========================================\n");

  int pids[3];
  int nices[3] = {0, 20, 39};

  for (int i = 0; i < 3; i++) {
    pids[i] = fork();
    if (pids[i] == 0) {
      burn_cpu(50000);
      exit(0);
    }
    setnice(pids[i], nices[i]);
  }

  // Let them run, then snapshot
  pause(30);
  printf("[Mid-run] All 3 processes running:\n");
  ps(0);

  for (int i = 0; i < 3; i++)
    wait(0);

  printf("[After] All exited. Check runtime ratios above.\n");
  printf("  Expect: nice=0 >> nice=20 >> nice=39 runtime\n");
  printf("  Expect: vruntime of all 3 should be SIMILAR (fair scheduler)\n");
  printf("TEST 2 DONE\n");
}

// ============================================================
// TEST 3: vruntime convergence
//   3 processes with same nice=20 should have nearly equal vruntime
// ============================================================
void test3_vruntime_convergence() {
  printf("\n========================================\n");
  printf("TEST 3: vruntime convergence (same nice)\n");
  printf("========================================\n");

  int pids[3];
  for (int i = 0; i < 3; i++) {
    pids[i] = fork();
    if (pids[i] == 0) {
      burn_cpu(30000);
      exit(0);
    }
  }

  pause(20);
  printf("[Snapshot] 3 processes, all nice=20:\n");
  ps(0);

  for (int i = 0; i < 3; i++)
    wait(0);

  printf("  Expect: vruntime of all 3 children ~ equal\n");
  printf("  Expect: runtime of all 3 children ~ equal\n");
  printf("  Expect: all eligible = true (no parent interference)\n");
  printf("TEST 3 DONE\n");
}

// ============================================================
// TEST 4: setnice recalculates vdeadline
//   Change nice mid-execution, vdeadline should change
// ============================================================
void test4_setnice_vdeadline() {
  printf("\n========================================\n");
  printf("TEST 4: setnice recalculates vdeadline\n");
  printf("========================================\n");

  int child = fork();
  if (child == 0) {
    burn_cpu(5000);

    printf("[Before setnice] nice=20:\n");
    ps(getpid());

    setnice(getpid(), 5);

    printf("[After setnice] nice=5:\n");
    ps(getpid());

    // vdeadline should be smaller gap now (higher weight = smaller weighted timeslice)
    // vdeadline = vruntime + 5000 * 1024 / weight_of_nice_5
    // weight_of_nice_5 = 29154, so delta = 5000*1024/29154 ~ 175
    // vs nice=20: delta = 5000*1024/1024 = 5000

    burn_cpu(5000);

    printf("[After more CPU] nice=5:\n");
    ps(getpid());

    exit(0);
  }
  wait(0);
  printf("  Check: vdeadline gap changed after setnice\n");
  printf("  nice=20 => vdeadline - vruntime ~ 5000\n");
  printf("  nice=5  => vdeadline - vruntime ~ 175\n");
  printf("TEST 4 DONE\n");
}

// ============================================================
// TEST 5: Wakeup behavior
//   After sleep, process should:
//   - Keep same vruntime and nice
//   - Get default time slice (5 ticks)
//   - Have vdeadline recalculated
// ============================================================
void test5_wakeup() {
  printf("\n========================================\n");
  printf("TEST 5: Wakeup behavior\n");
  printf("========================================\n");

  int child = fork();
  if (child == 0) {
    setnice(getpid(), 15);
    burn_cpu(5000);

    printf("[Before sleep] nice=15:\n");
    ps(getpid());

    pause(20);  // sleep for 20 ticks

    printf("[After wakeup] nice=15:\n");
    ps(getpid());

    // vruntime should be same as before sleep
    // runtime should be same as before sleep
    // vdeadline should be recalculated (vruntime + weighted_base_slice)

    burn_cpu(3000);
    printf("[After more CPU post-wakeup]:\n");
    ps(getpid());

    exit(0);
  }
  wait(0);
  printf("  Check: vruntime unchanged across sleep\n");
  printf("  Check: vdeadline recalculated on wakeup\n");
  printf("TEST 5 DONE\n");
}

// ============================================================
// TEST 6: Eligibility check
//   A process that ran much more than others → non-eligible
//   Fresh/sleeping processes that wake → eligible
// ============================================================
void test6_eligibility() {
  printf("\n========================================\n");
  printf("TEST 6: Eligibility\n");
  printf("========================================\n");

  // Fork 2 children: one burns CPU, one sleeps then wakes
  int hog = fork();
  if (hog == 0) {
    // CPU hog - will accumulate high vruntime
    burn_cpu(100000);
    exit(0);
  }

  int sleeper = fork();
  if (sleeper == 0) {
    // Sleep a lot, then wake
    burn_cpu(1000);  // tiny bit of CPU first
    pause(50);       // sleep

    // After wakeup, vruntime should be low → eligible
    // CPU hog's vruntime is high → possibly non-eligible
    printf("[Sleeper woke up] Eligibility snapshot:\n");
    ps(0);

    exit(0);
  }

  wait(0);
  wait(0);
  printf("  Check: sleeper should be eligible (low vruntime)\n");
  printf("  Check: CPU hog might be non-eligible if vruntime >> avg\n");
  printf("TEST 6 DONE\n");
}

// ============================================================
// TEST 7: Starvation prevention
//   Even nice=39 process must eventually run
// ============================================================
void test7_no_starvation() {
  printf("\n========================================\n");
  printf("TEST 7: No starvation (nice=39 must run)\n");
  printf("========================================\n");

  int low = fork();
  if (low == 0) {
    burn_cpu(5000);
    printf("  nice=39 process COMPLETED (not starved)\n");
    exit(0);
  }
  setnice(low, 39);  // 부모가 설정

  int high = fork();
  if (high == 0) {
    burn_cpu(5000);
    exit(0);
  }
  setnice(high, 0);  // 부모가 설정

  // Mid-run snapshot
  pause(15);
  printf("[Mid-run] nice=0 vs nice=39:\n");
  ps(0);

  wait(0);
  wait(0);
  printf("  If nice=39 completed → PASS (no starvation)\n");
  printf("TEST 7 DONE\n");
}

// ============================================================
// TEST 8: I/O-bound vs CPU-bound interaction
//   I/O process sleeps frequently, should remain eligible
//   and get scheduled quickly on wakeup (low vruntime)
// ============================================================
void test8_io_vs_cpu() {
  printf("\n========================================\n");
  printf("TEST 8: I/O-bound vs CPU-bound\n");
  printf("========================================\n");

  int cpu_pid = fork();
  if (cpu_pid == 0) {
    burn_cpu(50000);
    exit(0);
  }

  int io_pid = fork();
  if (io_pid == 0) {
    for (int round = 0; round < 10; round++) {
      burn_cpu(100);   // 매우 짧은 CPU burst
      pause(10);       // 긴 I/O wait
    }

    printf("[I/O process done] Final snapshot:\n");
    ps(0);
    exit(0);
  }

  wait(0);
  wait(0);
  printf("  Check: I/O process has much lower runtime than CPU process\n");
  printf("  Check: I/O process vruntime should be lower\n");
  printf("  Check: I/O process should be eligible when running\n");
  printf("TEST 8 DONE\n");
}

// ============================================================
// TEST 9: Multiple nice levels - 5 processes
//   nice=0, 10, 20, 30, 39
//   Runtime must be strictly decreasing in this order
// ============================================================
void test9_five_priorities() {
  printf("\n========================================\n");
  printf("TEST 9: 5 priority levels\n");
  printf("========================================\n");

  int nices[5] = {0, 10, 20, 30, 39};
  int pids[5];

  for (int i = 0; i < 5; i++) {
    pids[i] = fork();
    if (pids[i] == 0) {
      burn_cpu(80000);
      exit(0);
    }
    setnice(pids[i], nices[i]);  // 부모가 설정
  }

  pause(40);
  printf("[Mid-run] 5 processes (nice=0,10,20,30,39):\n");
  ps(0);

  for (int i = 0; i < 5; i++)
    wait(0);

  printf("  Expect: runtime(nice=0) > runtime(nice=10) > ... > runtime(nice=39)\n");
  printf("  Expect: vruntime of ALL 5 ~ similar (fairness)\n");
  printf("TEST 9 DONE\n");
}

// ============================================================
// TEST 10: Rapid fork/exit stress
//   Many short-lived children to test vruntime inheritance stability
// ============================================================
void test10_rapid_fork() {
  printf("\n========================================\n");
  printf("TEST 10: Rapid fork/exit stress\n");
  printf("========================================\n");

  for (int i = 0; i < 10; i++) {
    int c = fork();
    if (c == 0) {
      burn_cpu(1000);
      exit(0);
    }
    // Don't wait — let them accumulate
  }

  pause(5);
  printf("[Many children running]:\n");
  ps(0);

  // Now reap all
  for (int i = 0; i < 10; i++)
    wait(0);

  printf("  Check: no crash, no panic, all children reaped\n");
  printf("TEST 10 DONE\n");
}

// ============================================================
// MAIN
// ============================================================
int main(int argc, char *argv[]) {
  printf("============================================================\n");
  printf("   EEVDF SCHEDULER COMPREHENSIVE TEST SUITE\n");
  printf("============================================================\n");

  test1_fork_inherit();
  test2_fairness();
  test3_vruntime_convergence();
  test4_setnice_vdeadline();
  test5_wakeup();
  test6_eligibility();
  test7_no_starvation();
  test8_io_vs_cpu();
  test9_five_priorities();
  test10_rapid_fork();

  printf("\n============================================================\n");
  printf("   ALL TESTS COMPLETE\n");
  printf("============================================================\n");
  printf("[Final system state]:\n");
  ps(0);

  exit(0);
}
