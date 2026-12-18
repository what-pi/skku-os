#include "../kernel/types.h"
#include "../kernel/stat.h"
#include "user.h"
#include "../kernel/fcntl.h"
#include "../kernel/memlayout.h"
#include "../kernel/param.h"
#include "../kernel/spinlock.h"
#include "../kernel/sleeplock.h"
#include "../kernel/fs.h"
#include "../kernel/syscall.h"

#define PGSIZE 4096

void
chk(int c, const char *t)
{
  printf("[%s] %s\n", c ? "OK" : "FAIL", t);
}

int
main(int argc, char *argv[])
{
  int f0, f1;
  char *p;

  printf("=== anon populate ===\n");
  f0 = freemem();
  uint64 a1 = mmap(0, PGSIZE * 4, PROT_READ | PROT_WRITE,
                   MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
  chk(a1 != 0, "mmap");
  chk(f0 - freemem() >= 4, "alloc");
  p = (char *)a1;
  p[0] = 'A';
  p[PGSIZE] = 'B';
  chk(p[0] == 'A', "rw");
  munmap(a1);
  chk(freemem() >= f0 - 1, "free");

  printf("\n=== anon lazy ===\n");
  f0 = freemem();
  uint64 a2 = mmap(PGSIZE * 4, PGSIZE * 3, PROT_READ | PROT_WRITE,
                   MAP_ANONYMOUS, -1, 0);
  chk(f0 - freemem() <= 1, "no alloc");
  p = (char *)a2;
  p[0] = 'X';
  p[PGSIZE] = 'Y';
  p[PGSIZE * 2] = 'Z';
  chk(f0 - freemem() >= 3, "faulted");
  munmap(a2);

  printf("\n=== file populate ===\n");
  int fd = open("README", O_RDONLY);
  uint64 a3 = mmap(PGSIZE * 8, PGSIZE, PROT_READ, MAP_POPULATE, fd, 0);
  chk(a3 != 0, "mmap");
  char buf[3];
  read(fd, buf, 3);
  p = (char *)a3;
  chk(p[0] == buf[0] && p[1] == buf[1], "content");
  munmap(a3);
  close(fd);

  printf("\n=== file lazy ===\n");
  fd = open("README", O_RDONLY);
  f0 = freemem();
  uint64 a4 = mmap(PGSIZE * 12, PGSIZE, PROT_READ, 0, fd, 0);
  chk(f0 - freemem() <= 1, "no alloc");
  volatile char t = ((char *)a4)[0];
  (void)t;
  chk(f0 - freemem() >= 1, "faulted");
  munmap(a4);
  close(fd);

  printf("\n=== fork ===\n");
  uint64 a5 = mmap(PGSIZE * 16, PGSIZE, PROT_READ | PROT_WRITE,
                   MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
  p = (char *)a5;
  p[0] = 'H';
  if (fork() == 0) {
    chk(((char *)a5)[0] == 'H', "child");
    ((char *)a5)[0] = 'Z';
    munmap(a5);
    exit(0);
  }
  int s;
  wait(&s);
  chk(p[0] == 'H', "parent ok");
  munmap(a5);

  printf("\n=== errors ===\n");
  chk(mmap(PGSIZE * 32, PGSIZE, PROT_READ, 0, -1, 0) == 0, "no fd");
  fd = open("README", O_RDONLY);
  chk(mmap(PGSIZE * 32, PGSIZE, PROT_READ | PROT_WRITE,
           MAP_POPULATE, fd, 0) == 0, "prot");
  close(fd);
  chk(munmap(0x40000000 + PGSIZE * 60) == -1, "bad addr");
  chk(mmap(PGSIZE * 32, 0, PROT_READ, MAP_ANONYMOUS, -1, 0) == 0, "zero len");

  printf("\n=== freemem ===\n");
  f0 = freemem();
  uint64 b1 = mmap(0, PGSIZE * 2, PROT_READ | PROT_WRITE,
                   MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
  f1 = freemem();
  munmap(b1);
  chk(freemem() > f1, "freed");

  printf("\n=== DONE ===\n");
  exit(0);
}
