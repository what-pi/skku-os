#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"


void test1() {

    int *first;
    first = (int *) sbrk(4096);
    *first = 100;

    int r = 0;
    int w = 0;
    int bw = 0;

    void *ptr;
    swapstat(&r, &w);

    int pid = fork();
    for (int i=0; i<40 * 1024; i++) {
        ptr = sbrk(4096);
        if (ptr == (void*)-1) {
          printf("sbrk failed at i=%d\n", i);
          break;
        }
        *(int *)ptr = i;
        bw = w;
        swapstat(&r, &w);
        if (w != bw) {
          printf("w: %d i: %d\n", w, i);
        }
        // deadlock?
        printf("=\n");
    }
    if (pid != 0) {
      printfree();
      printf("==========test1==========\n");
      printf("before r: %d\n", r);
      printf("%d", *first);
      swapstat(&r, &w);
      printf("after r: %d\n", r);
      printf("after w: %d\n", w);
    }
}


int main() {
    test1();
}

