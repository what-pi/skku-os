#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"


void test1() {

    int *first;
    first = (int *) sbrk(4096);
    *first = 100;

    int r = 0;
    int w = 0;

    void *ptr;
    swapstat(&r, &w);
    int pid = fork();
    int pid2 = fork();
    for (int i=0; i<200; i++) {
        ptr = sbrk(4096);
        if (ptr == (void*)-1) {
          printf("sbrk failed at i=%d\n", i);
          break;
        }
        *(int *)ptr = i;
        if (i % 50 == 0) {
          swapstat(&r, &w);
          printf("r: %d, w: %d, i: %d\n", r, w, i);
        }
    }
    if (pid != 0 && pid2 != 0) {
      wait(0);
      wait(0);
      wait(0);
      printfree();
      printf("==========test1==========\n");
      printf("before r: %d\n", r);
      printf("before w: %d\n", w);
      printf("first: %d\n", *first);
      swapstat(&r, &w);
      printf("after r: %d\n", r);
      printf("after w: %d\n", w);
    }
}

void test2_fork_integrity() {
    printf("==========test2==========\n");

    int n = 1500;
    void *base = sbrk(0);

    for (int i = 0; i < n; i++) {
        int *p = (int*)sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) { n = i; break; }
        *p = i + 100;
    }

    int pid = fork();
    if (pid < 0) {
        printf("fork failed\n");
        return;
    }

    if (pid == 0) {
        int fail = 0;
        for (int i = 0; i < n; i++) {
            int *p = (int*)((uint64)base + (uint64)i * 4096);
            if (*p != i + 100) {
                printf("child mismatch at %d: %d\n", i, *p);
                fail++;
            }
            *p = i + 9999; // 자식만 수정
        }
        printf("child: %s (fail=%d)\n", fail == 0 ? "PASS" : "FAIL", fail);
        exit(0);
    } else {
        wait(0);
        int fail = 0;
        for (int i = 0; i < n; i++) {
            int *p = (int*)((uint64)base + (uint64)i * 4096);
            if (*p != i + 100) {
                printf("parent corrupted at %d: got %d\n", i, *p);
                fail++;
            }
        }
        printf("parent: %s (fail=%d)\n", fail == 0 ? "PASS" : "FAIL", fail);
        printf("test 2: %s\n", fail == 0 ? "PASS" : "FAIL");
    }
}

void run_isolated(void (*test_fn)(), const char *name) {
    printf("\n>>> Running %s <<<\n", name);
    int pid = fork();
    if (pid == 0) {
        test_fn();
        exit(0);
    } else if (pid > 0) {
        int status;
        wait(&status);
    } else {
        printf("fork failed for %s\n", name);
    }
}

int main() {
    run_isolated(test1,                   "test1 (original)");
    run_isolated(test2_fork_integrity,    "test2 fork integrity");
    printf("completed\n");
    exit(0);
}