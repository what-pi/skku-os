#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/param.h"
#include "user/user.h"
#include "kernel/fcntl.h"

// ─── 상수 ────────────────────────────────────────────────
#define MMAPBASE     0x40000000
#define PGSIZE       4096
#define PROT_READ    0x1
#define PROT_WRITE   0x2
#define MAP_ANONYMOUS 0x1
#define MAP_POPULATE  0x2

// ─── 헬퍼 ────────────────────────────────────────────────
static int pass_cnt = 0;
static int fail_cnt = 0;

static void PASS(const char *msg) {
    printf("[PASS] %s\n", msg);
    pass_cnt++;
}

static void FAIL(const char *msg) {
    printf("[FAIL] %s\n", msg);
    fail_cnt++;
}

static void CHECK(int cond, const char *msg) {
    if (cond) PASS(msg);
    else       FAIL(msg);
}

// // freemem 변화 확인: expected_delta 만큼 바뀌었는지 (음수 = 감소)
// static void CHECK_FREEMEM_DELTA(int before, int expected_delta, const char *msg) {
//     int after = freemem();
//     int delta = after - before;
//     if (delta == expected_delta) {
//         printf("[PASS] %s (delta=%d)\n", msg, delta);
//         pass_cnt++;
//     } else {
//         printf("[FAIL] %s (expected delta=%d, got delta=%d, before=%d after=%d)\n",
//                msg, expected_delta, delta, before, after);
//         fail_cnt++;
//     }
// }

// ─────────────────────────────────────────────────────────
// Test 1: Anonymous + MAP_POPULATE
// ─────────────────────────────────────────────────────────
void test1_anon_populate(void) {
    printf("\n=== Test 1: Anonymous MAP_POPULATE ===\n");

    int fm0 = freemem();
    uint64 addr = (uint64)mmap(0, PGSIZE * 4, PROT_READ | PROT_WRITE,
                               MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
    CHECK(addr == MMAPBASE, "mmap returns MMAPBASE+0");
    CHECK(freemem() <= fm0 - 4, "freemem decreased by 4 after populate");

    // 읽기/쓰기 확인
    char *p = (char *)addr;
    int ok = 1;
    for (int i = 0; i < PGSIZE * 4; i++) {
        if (p[i] != 0) { ok = 0; break; }
    }
    CHECK(ok, "anon pages initialized to zero");

    for (int i = 0; i < PGSIZE * 4; i++) p[i] = (char)(i & 0xFF);
    ok = 1;
    for (int i = 0; i < PGSIZE * 4; i++) {
        if (p[i] != (char)(i & 0xFF)) { ok = 0; break; }
    }
    CHECK(ok, "write & readback succeeds");

    int fm1 = freemem();
    CHECK(munmap(addr) == 1, "munmap returns 1");
    CHECK(freemem() == fm1 + 4, "freemem restored after munmap");
}

// ─────────────────────────────────────────────────────────
// Test 2: Anonymous + demand paging (no MAP_POPULATE)
// ─────────────────────────────────────────────────────────
void test2_anon_demand(void) {
    printf("\n=== Test 2: Anonymous demand paging ===\n");

    int fm0 = freemem();
    uint64 addr = (uint64)mmap(0, PGSIZE * 4, PROT_READ | PROT_WRITE,
                               MAP_ANONYMOUS, -1, 0);
    CHECK(addr == MMAPBASE, "mmap returns MMAPBASE+0");
    // demand: 아직 물리 페이지 할당 없음
    CHECK(freemem() == fm0, "freemem unchanged after lazy mmap");

    char *p = (char *)addr;
    // page fault → 할당
    p[0] = 'A';
    CHECK(freemem() <= fm0 - 1, "freemem decreased after first page fault");

    // 나머지 페이지도 touch
    p[PGSIZE]     = 'B';
    p[PGSIZE * 2] = 'C';
    p[PGSIZE * 3] = 'D';
    CHECK(freemem() <= fm0 - 4, "freemem decreased after all pages touched");

    CHECK(p[0] == 'A' && p[PGSIZE] == 'B' &&
          p[PGSIZE*2] == 'C' && p[PGSIZE*3] == 'D',
          "demand-paged data correct");

    int fm1 = freemem();
    CHECK(munmap(addr) == 1, "munmap returns 1");
    CHECK(freemem() == fm1 + 4, "freemem restored after munmap");
}

// ─────────────────────────────────────────────────────────
// Test 3: File mapping + MAP_POPULATE
// ─────────────────────────────────────────────────────────
void test3_file_populate(void) {
    printf("\n=== Test 3: File mapping MAP_POPULATE ===\n");

    int fd = open("README", 0);  // O_RDONLY = 0
    CHECK(fd >= 0, "open README ok");
    if (fd < 0) return;

    // README 크기를 1 페이지로 가정 (실제 테스트에서는 크게 만들어줌)
    int fm0 = freemem();
    uint64 addr = (uint64)mmap(0, PGSIZE, PROT_READ,
                               MAP_POPULATE, fd, 0);
    CHECK(addr == MMAPBASE, "file mmap returns MMAPBASE+0");
    CHECK(freemem() == fm0 - 1, "freemem decreased by 1 (populate)");

    char *p = (char *)addr;
    // README는 비어있지 않아야 함
    CHECK(p[0] != 0 || p[1] != 0 || p[2] != 0, "file content loaded");

    // 파일 직접 읽기와 비교
    char buf[64];
    int n = read(fd, buf, 64);  // 첫 64바이트
    // fd offset이 이동했으므로 시작부터 재비교는 아님 - 그냥 내용 로드 확인만
    CHECK(n >= 0, "read from fd ok");

    int fm1 = freemem();
    CHECK(munmap(addr) == 1, "munmap file mapping ok");
    CHECK(freemem() == fm1 + 1, "freemem restored");
    close(fd);
}

// ─────────────────────────────────────────────────────────
// Test 4: File mapping + demand paging
// ─────────────────────────────────────────────────────────
void test4_file_demand(void) {
    printf("\n=== Test 4: File mapping demand paging ===\n");

    int fd = open("README", 0);
    CHECK(fd >= 0, "open README ok");
    if (fd < 0) return;

    int fm0 = freemem();
    uint64 addr = (uint64)mmap(0, PGSIZE, PROT_READ,
                               0, fd, 0);   // flags=0: file, no populate
    CHECK(addr == MMAPBASE, "file demand mmap returns MMAPBASE+0");
    CHECK(freemem() == fm0, "freemem unchanged before fault");

    volatile char *p = (volatile char *)addr;
    // page fault 발생 → 파일 내용 로드
    volatile char c = p[0];
    (void)c;
    CHECK(freemem() <= fm0 - 1, "freemem decreased after page fault");

    CHECK(munmap(addr) == 1, "munmap file demand ok");
    close(fd);
}

// ─────────────────────────────────────────────────────────
// Test 5: freemem 기본 검증
// ─────────────────────────────────────────────────────────
void test5_freemem(void) {
    printf("\n=== Test 5: freemem basic ===\n");

    int fm0 = freemem();
    CHECK(fm0 > 0, "freemem > 0");

    // 1페이지 anon populate
    uint64 a1 = (uint64)mmap(0, PGSIZE, PROT_READ | PROT_WRITE,
                              MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
    CHECK(a1 != 0, "mmap 1 page ok");
    CHECK(freemem() == fm0 - 1, "freemem -1 after 1-page mmap");

    // 2페이지 더
    uint64 a2 = (uint64)mmap(PGSIZE, PGSIZE * 2, PROT_READ | PROT_WRITE,
                              MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
    CHECK(a2 != 0, "mmap 2 more pages ok");
    CHECK(freemem() == fm0 - 3, "freemem -3 total");

    munmap(a1);
    CHECK(freemem() == fm0 - 2, "freemem +1 after first munmap");

    munmap(a2);
    CHECK(freemem() == fm0, "freemem restored after all munmap");
}

// ─────────────────────────────────────────────────────────
// Test 6: fork 후 파일 맵 내용 동일성
// ─────────────────────────────────────────────────────────
void test6_fork_filemap(void) {
    printf("\n=== Test 6: fork + file mapping content ===\n");

    int fd = open("README", 0);
    CHECK(fd >= 0, "open README");
    if (fd < 0) return;

    uint64 addr = (uint64)mmap(0, PGSIZE, PROT_READ,
                               MAP_POPULATE, fd, 0);
    CHECK(addr == MMAPBASE, "parent: file mmap ok");

    char parent_byte = ((char *)addr)[0];

    int pid = fork();
    if (pid == 0) {
        // 자식: 같은 주소의 첫 바이트 확인
        char child_byte = ((char *)addr)[0];
        if (child_byte == parent_byte) {
            printf("[CHILD-PASS] file map content matches parent\n");
        } else {
            printf("[CHILD-FAIL] file map content differs: parent=%d child=%d\n",
                   (int)parent_byte, (int)child_byte);
        }
        munmap(addr);
        close(fd);
        exit(0);
    } else {
        wait(0);
        CHECK(1, "fork file mapping child exited ok");
        munmap(addr);
        close(fd);
    }
}

// ─────────────────────────────────────────────────────────
// Test 7: fork 후 freemem
// ─────────────────────────────────────────────────────────
void test7_fork_freemem(void) {
    printf("\n=== Test 7: fork freemem ===\n");

    int fm0 = freemem();

    // 2페이지 populate mmap
    uint64 addr = (uint64)mmap(0, PGSIZE * 2, PROT_READ | PROT_WRITE,
                               MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
    CHECK(addr == MMAPBASE, "mmap 2 pages before fork");
    int fm1 = freemem();
    CHECK(fm1 == fm0 - 2, "freemem -2 before fork");

    int pid = fork();
    if (pid == 0) {
        // 자식: mmap 영역이 복사되었으므로 freemem 더 감소
        // 그냥 쓰고 exit
        char *p = (char *)addr;
        p[0] = 'X';
        munmap(addr);
        exit(0);
    } else {
        int fm2 = freemem();
        // fork 직후: 자식도 2페이지 할당 → 부모 관점에서 freemem 더 감소
        CHECK(fm2 <= fm1 - 2, "freemem decreased after fork (child pages copied)");
        wait(0);
        // 자식 exit 후 자식 페이지 해제
        int fm3 = freemem();
        CHECK(fm3 >= fm2, "freemem recovered after child exits");
        munmap(addr);
        CHECK(freemem() >= fm0 - 1, "freemem largely restored after munmap");
    }
}

// ─────────────────────────────────────────────────────────
// Test 8: munmap 에러 처리
// ─────────────────────────────────────────────────────────
void test8_munmap_error(void) {
    printf("\n=== Test 8: munmap error handling ===\n");

    // 존재하지 않는 주소
    CHECK(munmap((uint64)MMAPBASE) == -1, "munmap nonexistent addr returns -1");

    // 0 주소
    CHECK(munmap(0) == -1, "munmap 0 returns -1");

    // 페이지 정렬 안 된 주소
    CHECK(munmap((uint64)(MMAPBASE + 1)) == -1,
          "munmap unaligned addr returns -1");
}

// ─────────────────────────────────────────────────────────
// Test 9: mmap 에러 처리
// ─────────────────────────────────────────────────────────
void test9_mmap_error(void) {
    printf("\n=== Test 9: mmap error handling ===\n");

    // 길이 0
    CHECK(mmap(0, 0, PROT_READ, MAP_ANONYMOUS, -1, 0) == 0,
          "mmap length=0 returns 0");

    // 페이지 정렬 안 된 주소
    CHECK(mmap(1, PGSIZE, PROT_READ, MAP_ANONYMOUS, -1, 0) == 0,
          "mmap unaligned addr returns 0");

    // 페이지 정렬 안 된 길이
    CHECK(mmap(0, PGSIZE + 1, PROT_READ, MAP_ANONYMOUS, -1, 0) == 0,
          "mmap unaligned length returns 0");

    // 파일 매핑인데 fd=-1
    // (flags=0 → file mapping, fd should be valid)
    // 이 경우 spec상 fd<0이면 fail
    CHECK(mmap(0, PGSIZE, PROT_READ, 0, -1, 0) == 0,
          "file mmap with fd=-1 returns 0");
}

// ─────────────────────────────────────────────────────────
// Test 10: Page fault handler – demand anon, 다중 페이지
// ─────────────────────────────────────────────────────────
void test10_pagefault_demand(void) {
    printf("\n=== Test 10: Page fault handler (demand anon) ===\n");

    int fm0 = freemem();
    uint64 addr = (uint64)mmap(0, PGSIZE * 8, PROT_READ | PROT_WRITE,
                               MAP_ANONYMOUS, -1, 0);
    CHECK(addr != 0, "mmap 8 pages demand");
    CHECK(freemem() == fm0, "no pages allocated yet");

    char *p = (char *)addr;
    // 페이지 하나씩 touch
    for (int i = 0; i < 8; i++) {
        p[i * PGSIZE] = (char)(i + 1);
        CHECK(freemem() == fm0 - (i + 1),
              "freemem decremented per page fault");
    }

    // 데이터 유지 확인
    int ok = 1;
    for (int i = 0; i < 8; i++) {
        if (p[i * PGSIZE] != (char)(i + 1)) { ok = 0; break; }
    }
    CHECK(ok, "demand-paged data preserved across all 8 pages");

    munmap(addr);
    CHECK(freemem() == fm0, "freemem fully restored");
}

// ─────────────────────────────────────────────────────────
// Test 11: 파일 매핑 내용 정확성 (populate vs demand 비교)
// ─────────────────────────────────────────────────────────
void test11_file_content_compare(void) {
    printf("\n=== Test 11: File map content accuracy ===\n");

    int fd = open("README", 0);
    CHECK(fd >= 0, "open README");
    if (fd < 0) return;

    // populate 버전
    uint64 pop_addr = (uint64)mmap(0, PGSIZE, PROT_READ,
                                   MAP_POPULATE, fd, 0);
    // demand 버전 (다른 오프셋에 매핑)
    uint64 dem_addr = (uint64)mmap(PGSIZE, PGSIZE, PROT_READ,
                                   0, fd, 0);

    CHECK(pop_addr == MMAPBASE,         "populate mmap addr ok");
    CHECK(dem_addr == MMAPBASE + PGSIZE, "demand mmap addr ok");

    // demand page fault 유발
    volatile char *dp = (volatile char *)dem_addr;
    volatile char c = dp[0]; (void)c;

    // 두 버전의 내용 비교
    char *pp = (char *)pop_addr;
    int ok = 1;
    for (int i = 0; i < PGSIZE; i++) {
        if (pp[i] != dp[i]) { ok = 0; break; }
    }
    CHECK(ok, "populate and demand file maps have identical content");

    munmap(pop_addr);
    munmap(dem_addr);
    close(fd);
}

// ─────────────────────────────────────────────────────────
// Test 12: fork 후 anon 매핑 내용 동일성
// ─────────────────────────────────────────────────────────
void test12_fork_anon_content(void) {
    printf("\n=== Test 12: fork + anon mapping content ===\n");

    uint64 addr = (uint64)mmap(0, PGSIZE, PROT_READ | PROT_WRITE,
                               MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
    CHECK(addr == MMAPBASE, "anon mmap before fork");

    char *p = (char *)addr;
    for (int i = 0; i < 16; i++) p[i] = (char)(0xAB + i);

    int pid = fork();
    if (pid == 0) {
        int ok = 1;
        for (int i = 0; i < 16; i++) {
            if (p[i] != (char)(0xAB + i)) { ok = 0; break; }
        }
        if (ok) printf("[CHILD-PASS] anon fork content matches\n");
        else    printf("[CHILD-FAIL] anon fork content differs\n");
        exit(0);
    } else {
        wait(0);
        CHECK(1, "fork anon child exited");
        munmap(addr);
    }
}

// ─────────────────────────────────────────────────────────
// Test 13: 여러 mmap 영역 순서대로 할당/해제
// ─────────────────────────────────────────────────────────
void test13_multiple_mmaps(void) {
    printf("\n=== Test 13: Multiple mmap regions ===\n");

    int fm0 = freemem();
    uint64 a[4];
    for (int i = 0; i < 4; i++) {
        a[i] = (uint64)mmap((uint64)(i * PGSIZE), PGSIZE,
                             PROT_READ | PROT_WRITE,
                             MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
        CHECK(a[i] == (uint64)(MMAPBASE + i * PGSIZE),
              "sequential mmap addr correct");
    }
    CHECK(freemem() == fm0 - 4, "freemem -4 after 4 mmaps");

    // 가운데 두 개 먼저 해제
    CHECK(munmap(a[1]) == 1, "munmap a[1]");
    CHECK(munmap(a[2]) == 1, "munmap a[2]");
    CHECK(freemem() == fm0 - 2, "freemem -2 after 2 munmaps");

    CHECK(munmap(a[0]) == 1, "munmap a[0]");
    CHECK(munmap(a[3]) == 1, "munmap a[3]");
    CHECK(freemem() == fm0,  "freemem fully restored");
}

// ─────────────────────────────────────────────────────────
// Test 14: PROT_READ only – write page fault should kill
// ─────────────────────────────────────────────────────────
void test14_readonly_fault(void) {
    printf("\n=== Test 14: PROT_READ only write fault (child should die) ===\n");

    uint64 addr = (uint64)mmap(0, PGSIZE, PROT_READ,
                               MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
    CHECK(addr == MMAPBASE, "read-only mmap ok");

    int pid = fork();
    if (pid == 0) {
        // 이 쓰기는 page fault 15 → write to read-only → process killed
        char *p = (char *)addr;
        p[0] = 'X';   // should trigger kill
        exit(0);      // should NOT reach here
    } else {
        int status;
        wait(&status);
        // 자식이 killed 되어야 함 (exit status != 0)
        CHECK(status != 0, "read-only write fault kills child");
        munmap(addr);
    }
}

// ─────────────────────────────────────────────────────────
// Main
// ─────────────────────────────────────────────────────────
int main(void) {
    printf("========================================\n");
    printf("  P3 Virtual Memory Test Suite\n");
    printf("========================================\n");

    test1_anon_populate();
    test2_anon_demand();
    test3_file_populate();
    test4_file_demand();
    test5_freemem();
    test6_fork_filemap();
    test7_fork_freemem();
    test8_munmap_error();
    test9_mmap_error();
    test10_pagefault_demand();
    test11_file_content_compare();
    test12_fork_anon_content();
    test13_multiple_mmaps();
    test14_readonly_fault();

    printf("\n========================================\n");
    printf("  Results: PASS=%d  FAIL=%d\n", pass_cnt, fail_cnt);
    printf("========================================\n");

    exit(0);
}
