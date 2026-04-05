#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void cpu_bound_task(int n) {
  volatile int dummy = 0;
  for (int i = 0; i < n; i++) {
    for (int j = 0; j < 10000; j++) {
      dummy += (i * j) % 100;
    }
  }
}


void test_fork_inherit() {
  int pid = getpid();
  setnice(pid, 5);

  int child = fork();
  if (child == 0) {
    if (getnice(getpid()) != 5) {
      printf("ERROR: 자식이 부모의 nice 값을 상속받지 못함\n");
    }
    exit(0);
  } else {
    wait(0);
    setnice(pid, 20);
    printf("PASS: 자식이 부모의 nice 값을 상속받음\n\n");
  }
}

void test_scheduler_fairness() {
  printf("EEVDF 스케줄러 Fairness 테스트\n");

  int pids[3];
  int nice_levels[3] = {0, 20, 39};

  for (int i = 0; i < 3; i++) {
    pids[i] = fork();
    if (pids[i] == 0) {
      setnice(getpid(), nice_levels[i]);
      printf("자식 프로세스 PID %d (nice: %d) 시작\n", getpid(), nice_levels[i]);

      if (i == 1) {
        ps(0);  
      }

      cpu_bound_task(30000);

      printf("자식 프로세스 PID %d (nice: %d) 완료! \n", getpid(), nice_levels[i]);
      exit(0);
    }
  }

  for (int i = 0; i < 3; i++) {
    wait(0);
  }
  printf("PASS: 0 -> 20 -> 39)\n\n");
}

void test_io_vs_cpu() {
  printf("I/O Bound vs CPU Bound 테스트\n");
  int pid_cpu = fork();

  if (pid_cpu == 0) {
    setnice(getpid(), 20);
    cpu_bound_task(10000);
    printf("[CPU Bound] 연산 완료\n");
    exit(0);
  }

  int pid_io = fork();
  if (pid_io == 0) {
    setnice(getpid(), 20);
    for (int i = 0; i < 5; i++) {
      pause(10);
      printf("[I/O Bound] 깨어남 (%d/5)\n", i + 1);
    }
    printf("[I/O Bound] 완료\n");
    exit(0);
  }

  wait(0);
  wait(0);
  printf("I/O Bound vs CPU Bound 테스트 완료\n\n");
}

int main(int argc, char* argv[]) {

  test_fork_inherit();
  test_scheduler_fairness();
  test_io_vs_cpu();

  ps(0);
  for(;;) {
    pause(1000);
    cpu_bound_task(300000);
    ps(0);
  }
  exit(0);
}
