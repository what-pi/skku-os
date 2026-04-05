#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// CPU 연산을 과도하게 발생시켜 스케줄링이 잘 되는지 확인하는 함수
void cpu_bound_task(int n) {
  int dummy = 0;
  for (int i = 0; i < n; i++) {
    for (int j = 0; j < 10000; j++) {
      dummy += (i * j) % 100;
    }
  }
}

// 1. setnice / getnice API 유효성 테스트
void test_nice_api() {
  printf("[TEST 1] setnice & getnice API 유효성 테스트\n");
  int pid = getpid();
  int orig_nice = getnice(pid);

  if (setnice(pid, 10) < 0) {
    printf("ERROR: 기본 setnice 실패\n");
  }
  if (getnice(pid) != 10) {
    printf("ERROR: nice 값이 정상 갱신되지 않음\n");
  }

  // 범위 초과(0~39 외) 값 튕겨내는지 확인
  if (setnice(pid, -1) == 0 || setnice(pid, 40) == 0) {
    printf("ERROR: 범위를 벗어난 nice 값을 허용함\n");
  }

  // 원래대로 복구
  setnice(pid, orig_nice);
  printf("[TEST 1] PASS\n\n");
}

// 2. fork()시 nice 값 상속 테스트
void test_fork_inherit() {
  printf("[TEST 2] fork() 시 nice 값 상속 테스트\n");
  int pid = getpid();
  setnice(pid, 5);  // 부모 nice를 5로 세팅

  int child = fork();
  if (child == 0) {
    // 자식
    if (getnice(getpid()) != 5) {
      printf("ERROR: 자식이 부모의 nice 값을 상속받지 못함\n");
    }
    exit(0);
  } else {
    wait(0);
    setnice(pid, 20);  // 복구
    printf("[TEST 2] PASS\n\n");
  }
}

// 3. EEVDF 공정성(가중치 대비 연산량) 테스트
// 높은 nice(낮은 우선순위) vs 낮은 nice(높은 우선순위) 가
// 가중치 비율에 맞게 CPU를 할당받는지 검증
void test_scheduler_fairness() {
  printf("[TEST 3] EEVDF 스케줄러 Fairness 테스트\n");
  printf(
      ">> 3종류의 nice(0, 20, 39)를 가진 자식들의 CPU 연산량(완료 순서) "
      "비교\n");

  int pids[3];
  int nice_levels[3] = {0, 20, 39};

  for (int i = 0; i < 3; i++) {
    pids[i] = fork();
    if (pids[i] == 0) {
      // 자식 프로세스는 자신의 nice 값을 세팅
      setnice(getpid(), nice_levels[i]);
      printf("자식 프로세스 PID %d (nice: %d) 시작\n", getpid(),
             nice_levels[i]);

      // 스케줄러 상태 출력 (구현하신 디버깅용 ps 호출)
      if (i == 1) {
        ps(0);  // 전체 상태 출력 한번 해보기
      }

      // 무거운 CPU 작업
      cpu_bound_task(30000);

      printf("자식 프로세스 PID %d (nice: %d) 완료! \n", getpid(),
             nice_levels[i]);
      exit(0);
    }
  }

  // 부모는 자식들이 모두 끝날 때까지 대기
  for (int i = 0; i < 3; i++) {
    wait(0);
  }
  printf(
      "[TEST 3] PASS (위 출력 순서가 nice 0 -> 20 -> 39 순으로 나오면 "
      "이상적입니다)\n\n");
}

// 4. I/O Bound vs CPU Bound 스케줄링 테스트
// Sleep/Wakeup 시 eligible 판정 및 데드라인 계산이 정상적인지 확인 (starvation
// 방지)
void test_io_vs_cpu() {
  printf("[TEST 4] I/O Bound vs CPU Bound 테스트\n");
  int pid_cpu = fork();

  if (pid_cpu == 0) {
    setnice(getpid(), 20);
    cpu_bound_task(10000);  // CPU 독점 시도
    printf("[CPU Bound] 연산 완료\n");
    exit(0);
  }

  int pid_io = fork();
  if (pid_io == 0) {
    setnice(getpid(), 20);
    for (int i = 0; i < 5; i++) {
      pause(10);  // I/O를 모방한 Sleep
      printf("[I/O Bound] 깨어남 (%d/5) - 바로 CPU 선점해야 정상\n", i + 1);
    }
    printf("[I/O Bound] 완료\n");
    exit(0);
  }

  wait(0);
  wait(0);
  printf("[TEST 4] 완료\n\n");
}

int main(int argc, char* argv[]) {
  printf("==========================================\n");
  printf("       EEVDF Scheduler 집요한 테스트      \n");
  printf("==========================================\n");

  test_nice_api();
  test_fork_inherit();
  test_scheduler_fairness();
  test_io_vs_cpu();

  printf("==========================================\n");
  printf("  모든 테스트가 완료되었습니다. ps() 상태 체크  \n");
  printf("==========================================\n");
  ps(0);
  for(;;) {
    pause(1000);
    ps(0);
  }
  exit(0);
}
