// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "proc.h"
#include "defs.h"
#include "fs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

// pa4: struct for page control
struct page pages[(PHYSTOP - KERNBASE)/PGSIZE];
struct page *page_lru_head;
struct page *last_lru;
int num_free_pages;
int num_lru_pages;
char (*swapmark)[CHARMAX];
int daemon;

struct spinlock lru_lock;

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  initlock(&lru_lock, "lru");
  freerange(end, (void*)PHYSTOP);
  printf("freepg after freerange: %d\n", num_free_pages);
  initswap();
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE) {
    kfree(p);
  }
}

void initswap() {
  swapmark = kalloc();
  for (int i = 0; i < CHARMAX; i++) {
    (*swapmark)[i] = 0;
  }
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&kmem.lock);
  r->next = kmem.freelist;
  kmem.freelist = r;
  num_free_pages++; // num_free는 kmem 락에 의존
  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
// pa4: kalloc function
void *
kalloc(void)
{
  struct run *r;
  // int sw = 0;

  // swap daemon
  acquire(&kmem.lock);
  if (daemon) {
    int nfp = num_free_pages;
    release(&kmem.lock);
    while (nfp <= 0) {
      if (swapout() != 0) {
        printf("kalloc: out of memory\n");
        return 0;
      }
      acquire(&kmem.lock);
      nfp = num_free_pages;
      release(&kmem.lock);
    }
  } else {
    daemon = 1;
    int nfp = num_free_pages;
    release(&kmem.lock);

    if (nfp < ((PHYSTOP - KERNBASE) / PGSIZE) / 10) {
      for (;;) {
        acquire(&kmem.lock);
        nfp = num_free_pages;
        release(&kmem.lock);
        if (nfp >= ((PHYSTOP - KERNBASE) / PGSIZE) * 3 / 10)
          break;
        if (swapout() != 0) {
          acquire(&kmem.lock);
          nfp = num_free_pages;
          release(&kmem.lock);
          if (nfp <= 0) {
            daemon = 0;
            printf("kalloc: out of memory\n");
            return 0;
          }
          goto kal;
        }
      }
    }
    kal:
      daemon = 0;
  }

  acquire(&kmem.lock);
  r = kmem.freelist;
  if(r) {
    kmem.freelist = r->next;
    num_free_pages--;
  }
  release(&kmem.lock);

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}

void 
lrupush(uint64 pa, char *vaddr, pagetable_t ptable) 
{
  uint64 pga = (pa - KERNBASE) / PGSIZE;
  
  acquire(&lru_lock);

  if (num_lru_pages < 0) {
    release(&lru_lock);
    printf("num_lru_pages: %d\n", num_lru_pages);
    panic("lrupush: num of lru pages is negative");
  }

  if (pages[pga].inlru == 1) {
    release(&lru_lock);
    printf("num_lru_pages: %d\n", num_lru_pages);
    panic("lrupush: page is already in lru list\n");
    return;
  }

  if (num_lru_pages == 0) {
    pages[pga].vaddr = vaddr;
    pages[pga].pagetable = ptable;
    pages[pga].prev = &pages[pga];
    pages[pga].next = &pages[pga];
    page_lru_head = &pages[pga];
    last_lru = &pages[pga];
  } else {
    // num >= 1
    pages[pga].vaddr = vaddr;
    pages[pga].pagetable = ptable;
    pages[pga].prev = page_lru_head->prev;
    pages[pga].next = page_lru_head;
    page_lru_head->prev->next = &pages[pga];
    page_lru_head->prev = &pages[pga];
  }
  pages[pga].inlru = 1;
  num_lru_pages++;
  release(&lru_lock);
}

int swapout() {
  struct proc *p = myproc();
  if (p == 0) return -1;

  // verifynumlru();
  // choose victim (only from current process)
  acquire(&lru_lock);
  if (num_lru_pages <= 0) {
    release(&lru_lock);
    return -1;
  }
  pte_t *pte;
  uint64 pa;
  struct page *victim = 0;
  struct page *cur = last_lru;
  struct page *start = cur;
  int full_round = 0;

  for (;;) {
    if (!cur->inlru) {
      release(&lru_lock);
      printf("num_lru_pages: %d\n", num_lru_pages);
      printf("num_free_pages: %d\n", num_free_pages);
      panic("swapout: inlru flag is not valid");
    }
    if (cur->pagetable == p->pagetable) {
      pte = walk(cur->pagetable, (uint64)cur->vaddr, 0);
      if ((uint64) pte == 0 || !(*pte & PTE_V)) {
        panic("swapout: pte is null pointer or not valid");
      }
      pa = PTE2PA(*pte);
      if (&pages[(pa - KERNBASE) / PGSIZE] != cur) {
        panic("swapout: pa is not correct with lru's va");
      }
      if (*pte & PTE_A) {
        *pte &= ~PTE_A;
      } else {
        victim = cur;
        break;
      }
    }
    cur = cur->next;
    if (cur == start) {
      full_round++;
      if (full_round >= 2) {
        // no victim found in current process
        release(&lru_lock);
        return -1;
      }
    }
  }

  // block search
  for (int i = 0; i < CHARMAX; i++) {
    for (int j=0; j<8; j++) {
      if (!((*swapmark)[i] & (1L << j))) {
        (*swapmark)[i] |= (1L << j);
        victim->inlru = 0;
        num_lru_pages--;
        if (num_lru_pages == 0) {
          page_lru_head = 0;
          last_lru = 0;
        } else {
          victim->prev->next = victim->next;
          victim->next->prev = victim->prev;
          if (victim == page_lru_head) {
            page_lru_head = victim->next;
          }
          if (victim == last_lru) {
            last_lru = victim->next;
          }
        }
        release(&lru_lock);

        swapwrite(pa, i * 8 + j);
        uint64 flags = PTE_FLAGS(*pte);
        flags &= ~PTE_V;
        flags |= PTE_S;
        *pte = (((uint64)i) << 13) | (((uint64)j) << 10) | flags;
        kfree((char*)pa);
        return 0;
      }
    }
  }
  printf("swapout: swapspace is full\n");
  release(&lru_lock);
  return -1;
}

void verifynumlru() {
  acquire(&lru_lock);
  if (last_lru == 0) {
    release(&lru_lock);
    return;
  }
  int cnt = 0;
  for (int i = 0; i < (PHYSTOP - KERNBASE)/PGSIZE; i++) {
    if (pages[i].inlru) {
      cnt++;
    }
  }
  int cntlist = 0;
  if (last_lru != last_lru->next) {
    struct page *cur = last_lru;
    for (;;) {
      cntlist++;
      cur = cur->next;
      if (cur == last_lru) {
        break;
      }
    }
  } else {
    if (last_lru->inlru) {
      cntlist = 1;
    }
  }
  if (cnt != num_lru_pages) {
    int n = num_lru_pages;
    release(&lru_lock);
    printf("num_lru_pages: %d\n", n);
    printf("inlru count: %d\n", cnt);
    printf("search count: %d\n", cntlist);
    panic("num_lru_pages is not correct");
  }
  if (cnt != cntlist) {
    int n = num_lru_pages;
    release(&lru_lock);
    printf("num_lru_pages: %d\n", n);
    printf("inlru count: %d\n", cnt);
    printf("search count: %d\n", cntlist);
    panic("num_lru_pages is not correct");
  }
  release(&lru_lock);
}

void printfree() {
    printf("freepg: %d\n", num_free_pages);
}