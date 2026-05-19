// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"

#define PGMAX SWAPMAX / (PGSIZE / BSIZE)
#define CHARMAX PGMAX / 8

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
struct page pages[PHYSTOP/PGSIZE];
struct page *page_lru_head;
struct page *last_lru;
int num_free_pages;
int num_lru_pages;
char (*swapmark)[CHARMAX];

struct spinlock lru_lock;

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  initlock(&lru_lock, "lru");
  freerange(end, (void*)PHYSTOP);
  initswap();
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
    num_free_pages++;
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
  num_free_pages++;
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

  acquire(&kmem.lock);
  if (num_free_pages < 0) {
    if (swapout() != 0) {
      printf("kalloc: out of memory");
      return 0;
    }
  }
  r = kmem.freelist;
  if(r)
    kmem.freelist = r->next;
    num_free_pages--;
  release(&kmem.lock);

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}

void 
lrupush (char *vaddr, pagetable_t ptable) 
{
  // num >= 1
  uint64 pg = PGROUNDDOWN((uint64) vaddr) / PGSIZE;
  acquire(&lru_lock);
  pages[pg].vaddr = vaddr;
  pages[pg].pagetable = ptable;
  pages[pg].prev = page_lru_head->prev;
  pages[pg].next = page_lru_head;
  page_lru_head->prev->next = &pages[pg];
  page_lru_head->prev = &pages[pg];
  num_lru_pages++;
  release(&lru_lock);
}

void 
lruinit(char *vaddr, pagetable_t ptable)
{
  uint64 pg = PGROUNDDOWN((uint64)vaddr) / PGSIZE;
  acquire(&lru_lock);
  pages[pg].vaddr = vaddr;
  pages[pg].pagetable = ptable;
  pages[pg].prev = &pages[pg];
  pages[pg].next = &pages[pg];
  page_lru_head = &pages[pg];
  last_lru = &pages[pg];
  num_lru_pages++;
  release(&lru_lock);
}

int swapout() {
  // choose victim
  acquire(&lru_lock);
  if (num_lru_pages<=0) {
    return -1;
  }
  pte_t *pte;
  for (;;) {
    last_lru = last_lru->next;
    *pte = walk(last_lru->pagetable, last_lru->vaddr, 0);
    if (*pte & PTE_A) {
      *pte &= ~PTE_A;
    } else {
      break;
    }
  }
  uint64 ptr = (uint64) last_lru->vaddr;
  // block search
  for (int i = 0; i < CHARMAX; i++) {
    for (int j=0; j<8; j++) {
      if (!((*swapmark)[i] & (1L << j))) {
        (*swapmark)[i] |= (1L << j);
        last_lru->prev->next = last_lru->next;
        last_lru->next->prev = last_lru->prev;
        num_lru_pages--;
        release(&lru_lock);

        swapwrite(ptr, i * 8 + j);
        *pte &= ~PTE_V;
        uint64 pa = PTE2PA(*pte);
        kfree((char*)pa);
        *pte = (((uint64)i) << 13) | (((uint64)j) << 10) | (*pte & (1L << 10));
        return 0;
      }
    }
  }
  release(&lru_lock);
  return -1;
}