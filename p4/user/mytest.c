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

// TEST 2: 기본 swap-out/in 데이터 무결성
// sbrk로 대량 할당 후 고유값 기록, 순차 읽기로 swap-in 데이터 확인
void test2_basic_swap() {
    printf("===== TEST 2: Basic swap-out/in =====\n");
    int r0, w0;
    swapstat(&r0, &w0);
    printfree();

    int n = 2000;
    void *base = sbrk(0);

    for (int i = 0; i < n; i++) {
        int *p = (int*)sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) {
            printf("sbrk failed at i=%d\n", i);
            n = i;
            break;
        }
        p[0] = i * 7 + 3;
    }

    printf("allocated %d pages\n", n);
    printfree();

    // 순차 검증 — 초기 페이지는 swap-out 되었을 가능성 높음
    int fail = 0;
    for (int i = 0; i < n; i++) {
        int *p = (int*)((uint64)base + (uint64)i * 4096);
        if (p[0] != i * 7 + 3) {
            printf("MISMATCH at i=%d: got %d, expected %d\n",
                   i, p[0], i * 7 + 3);
            fail++;
        }
    }

    int r1, w1;
    swapstat(&r1, &w1);
    printf("swap write sectors: %d, read sectors: %d\n", w1 - w0, r1 - r0);
    printf("TEST 2: %s (mismatches=%d)\n", fail == 0 ? "PASS" : "FAIL", fail);
}

// TEST 3: 역순 접근 LRU 검증
// 순서대로 쓰고 역순으로 읽어 LRU 교체 정책 동작 확인
void test3_reverse_access() {
    printf("===== TEST 3: Reverse access LRU =====\n");
    int r0, w0;
    swapstat(&r0, &w0);

    int n = 2500;
    void *base = sbrk(0);

    for (int i = 0; i < n; i++) {
        int *p = (int*)sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) { n = i; break; }
        *p = 0xDEAD0000 + i;
    }

    // 역순 읽기
    int fail = 0;
    for (int i = n - 1; i >= 0; i--) {
        int *p = (int*)((uint64)base + (uint64)i * 4096);
        if (*p != 0xDEAD0000 + i) {
            printf("FAIL at page %d: got 0x%x\n", i, *p);
            fail++;
        }
    }

    int r1, w1;
    swapstat(&r1, &w1);
    printf("sectors: w=%d r=%d\n", w1 - w0, r1 - r0);
    printf("TEST 3: %s (fail=%d)\n", fail == 0 ? "PASS" : "FAIL", fail);
}

// TEST 4: Fork 후 데이터 독립성
// fork 시 uvmcopy가 swap 페이지를 올바르게 복제하는지 확인
void test4_fork_integrity() {
    printf("===== TEST 4: Fork data independence =====\n");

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
        // 자식: 값 확인 후 수정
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
        // 부모: 원본 값이 유지되어야 함
        int fail = 0;
        for (int i = 0; i < n; i++) {
            int *p = (int*)((uint64)base + (uint64)i * 4096);
            if (*p != i + 100) {
                printf("parent corrupted at %d: got %d\n", i, *p);
                fail++;
            }
        }
        printf("parent: %s (fail=%d)\n", fail == 0 ? "PASS" : "FAIL", fail);
        printf("TEST 4: %s\n", fail == 0 ? "PASS" : "FAIL");
    }
}

// TEST 5: 다중 Fork 메모리 폭발
// 여러 프로세스가 동시에 메모리를 소비할 때 swap 안정성
void test5_multi_fork_pressure() {
    printf("===== TEST 5: Multi-fork pressure =====\n");
    int r0, w0;
    swapstat(&r0, &w0);

    for (int f = 0; f < 3; f++) {
        int pid = fork();
        if (pid == 0) {
            for (int i = 0; i < 700; i++) {
                int *p = (int*)sbrk(4096);
                if ((uint64)p == 0xffffffffffffffffULL) break;
                *p = getpid() * 1000 + i;
            }
            printf("child %d (pid=%d) survived\n", f, getpid());
            exit(0);
        }
    }
    for (int f = 0; f < 3; f++) wait(0);

    int r1, w1;
    swapstat(&r1, &w1);
    printf("total swap: w=%d r=%d\n", w1 - w0, r1 - r0);
    printf("TEST 5: PASS (no panic)\n");
}

// TEST 6: 페이지 전체 바이트 무결성
// 4096바이트 전체가 swap 후에도 보존되는지
void test6_full_page_integrity() {
    printf("===== TEST 6: Full page byte integrity =====\n");

    int n = 2500;
    void *base = sbrk(0);

    for (int i = 0; i < n; i++) {
        char *p = sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) { n = i; break; }
        memset(p, (i & 0xFF), 4096);
    }

    int fail = 0;
    for (int i = 0; i < n; i++) {
        char *p = (char*)((uint64)base + (uint64)i * 4096);
        char expected = (i & 0xFF);
        for (int j = 0; j < 4096; j++) {
            if (p[j] != expected) {
                printf("CORRUPT page %d byte %d: %d != %d\n",
                       i, j, p[j], expected);
                fail++;
                break;
            }
        }
    }
    printf("TEST 6: %s (corrupt pages=%d)\n", fail == 0 ? "PASS" : "FAIL", fail);
}

// TEST 7: sbrk 축소 후 재할당
// swap된 페이지를 sbrk(음수)로 해제한 뒤 다시 할당
void test7_sbrk_shrink() {
    printf("===== TEST 7: sbrk shrink with swap =====\n");

    int n = 2500;
    for (int i = 0; i < n; i++) {
        int *p = (int*)sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) { n = i; break; }
        *p = i;
    }

    printfree();

    // 절반 해제
    sbrk(-(n / 2) * 4096);
    printfree();

    // 다시 할당
    int ok = 1;
    for (int i = 0; i < 300; i++) {
        int *p = (int*)sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) {
            printf("re-alloc failed at %d\n", i);
            ok = 0;
            break;
        }
        *p = 0xBEEF;
    }
    printf("TEST 7: %s\n", ok ? "PASS" : "FAIL");
}

// TEST 8: 의사 랜덤 접근 (Thrashing)
// 비순차 접근으로 swap thrashing 상황에서 데이터 보존 확인
void test8_random_access() {
    printf("===== TEST 8: Pseudo-random access =====\n");
    int r0, w0;
    swapstat(&r0, &w0);

    int n = 2500;
    void *base = sbrk(0);

    for (int i = 0; i < n; i++) {
        int *p = (int*)sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) { n = i; break; }
        *p = i;
    }

    int fail = 0;
    unsigned int idx = 7;
    for (int round = 0; round < n * 2; round++) {
        idx = (idx * 1103515245 + 12345) & 0x7FFFFFFF;
        int i = idx % n;
        int *p = (int*)((uint64)base + (uint64)i * 4096);
        if (*p != i) {
            printf("FAIL: page[%d]=%d expected %d\n", i, *p, i);
            fail++;
            if (fail > 10) break;
        }
    }

    int r1, w1;
    swapstat(&r1, &w1);
    printf("thrash sectors: w=%d r=%d\n", w1 - w0, r1 - r0);
    printf("TEST 8: %s (fail=%d)\n", fail == 0 ? "PASS" : "FAIL", fail);
}

// TEST 9: Fork + 양쪽 grow
// fork 직후 부모와 자식 모두 sbrk로 추가 할당
void test9_fork_then_grow() {
    printf("===== TEST 9: Fork then both grow =====\n");

    int *base = (int*)sbrk(4096);
    *base = 42;

    int pid = fork();
    if (pid == 0) {
        for (int i = 0; i < 800; i++) {
            int *p = (int*)sbrk(4096);
            if ((uint64)p == 0xffffffffffffffffULL) break;
            *p = i + 10000;
        }
        if (*base != 42) {
            printf("child: base corrupted! %d\n", *base);
            exit(1);
        }
        printf("child: base OK\n");
        exit(0);
    } else {
        for (int i = 0; i < 800; i++) {
            int *p = (int*)sbrk(4096);
            if ((uint64)p == 0xffffffffffffffffULL) break;
            *p = i + 20000;
        }
        int status;
        wait(&status);
        if (*base != 42) {
            printf("parent: base corrupted! %d\n", *base);
            printf("TEST 9: FAIL\n");
            return;
        }
        printf("TEST 9: PASS\n");
    }
}

// TEST 10: Swap 공간 고갈
// 물리 메모리 + swap 모두 소진 시 graceful 실패 확인
void test10_swap_exhaustion() {
    printf("===== TEST 10: Swap space exhaustion =====\n");

    int i;
    for (i = 0; ; i++) {
        int *p = (int*)sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) {
            printf("sbrk failed at page %d\n", i);
            break;
        }
        *p = i;
        if (i % 500 == 0) {
            printf("  allocated %d pages...\n", i);
        }
    }
    printf("allocated %d pages before failure\n", i);
    printf("TEST 10: PASS (graceful, no panic)\n");
}

// TEST 11: 대량 write 후 첫 페이지 read
// 가장 오래된 페이지가 swap-in 되어 올바른 값을 반환하는지
void test11_oldest_page() {
    printf("===== TEST 11: Oldest page read-back =====\n");
    int r0, w0;
    swapstat(&r0, &w0);

    int *first = (int*)sbrk(4096);
    *first = 0xCAFEBABE;
    first[512] = 0xDEADBEEF;
    first[1023] = 0x12345678;

    int n = 2500;
    for (int i = 1; i < n; i++) {
        int *p = (int*)sbrk(4096);
        if ((uint64)p == 0xffffffffffffffffULL) { n = i; break; }
        p[0] = i;
    }

    // first 페이지는 가장 오래됨 → 반드시 swap-out 됐어야 함
    int fail = 0;
    if (first[0] != (int)0xCAFEBABE) {
        printf("first[0] = 0x%x\n", first[0]);
        fail++;
    }
    if (first[512] != (int)0xDEADBEEF) {
        printf("first[512] = 0x%x\n", first[512]);
        fail++;
    }
    if (first[1023] != 0x12345678) {
        printf("first[1023] = 0x%x\n", first[1023]);
        fail++;
    }

    int r1, w1;
    swapstat(&r1, &w1);
    printf("sectors: w=%d r=%d\n", w1 - w0, r1 - r0);
    printf("TEST 11: %s\n", fail == 0 ? "PASS" : "FAIL");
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
    run_isolated(test2_basic_swap,        "test2 basic swap");
    run_isolated(test3_reverse_access,    "test3 reverse LRU");
    run_isolated(test4_fork_integrity,    "test4 fork integrity");
    run_isolated(test5_multi_fork_pressure,"test5 multi-fork");
    run_isolated(test6_full_page_integrity,"test6 full page");
    run_isolated(test7_sbrk_shrink,       "test7 sbrk shrink");
    run_isolated(test8_random_access,     "test8 random access");
    run_isolated(test9_fork_then_grow,    "test9 fork+grow");
    run_isolated(test10_swap_exhaustion,  "test10 swap exhaust");
    run_isolated(test11_oldest_page,      "test11 oldest page");

    printf("\n===== ALL TESTS COMPLETE =====\n");
    exit(0);
}