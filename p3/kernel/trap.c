#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "proc.h"
#include "defs.h"
#include "file.h"

struct spinlock tickslock;
uint ticks;

extern char trampoline[], uservec[];

// in kernelvec.S, calls kerneltrap().
void kernelvec();

extern int devintr();
extern struct mmap_area mmap_areas[NMMAP];
extern struct spinlock mmap_lock;

void
trapinit(void)
{
  initlock(&tickslock, "time");
}

// set up to take exceptions and traps while in the kernel.
void
trapinithart(void)
{
  w_stvec((uint64)kernelvec);
}

//
// handle an interrupt, exception, or system call from user space.
// called from, and returns to, trampoline.S
// return value is user satp for trampoline.S to switch to.
//
uint64
usertrap(void)
{
  int which_dev = 0;

  if((r_sstatus() & SSTATUS_SPP) != 0)
    panic("usertrap: not from user mode");

  // send interrupts and exceptions to kerneltrap(),
  // since we're now in the kernel.
  w_stvec((uint64)kernelvec);  //DOC: kernelvec

  struct proc *p = myproc();
  
  // save user program counter.
  p->trapframe->epc = r_sepc();
  
  if(r_scause() == 8){
    // system call

    if(killed(p))
      kexit(-1);

    // sepc points to the ecall instruction,
    // but we want to return to the next instruction.
    p->trapframe->epc += 4;

    // an interrupt will change sepc, scause, and sstatus,
    // so enable only now that we're done with those registers.
    intr_on();

    syscall();
  } else if((which_dev = devintr()) != 0){
    // ok
  } else if (r_scause() == 15 || r_scause() == 13) {
    uint64 fault_va = r_stval();

    if (vmfault(p->pagetable, fault_va, (r_scause() == 13) ? 1 : 0) != 0) {
      // heap page fault handler success
    } else if (fault_va >= MMAP_BASE) {
      // mmap page fault handler
      uint64 va = PGROUNDDOWN(fault_va);
      int found = 0;
      acquire(&mmap_lock);
      for (int i = 0; i < NMMAP; i++) {
        if (!mmap_areas[i].used || mmap_areas[i].p != p)
          continue;
        struct mmap_area *ma = &mmap_areas[i];
        if (va < ma->addr + MMAP_BASE || va >= ma->addr + ma->length + MMAP_BASE)
          continue;
        
        found = 1;
        if ((ma->prot & PROT_READ) == 0 && r_scause() == 13) {
          printf("usertrap(): read from non-readable page pid=%d, va=0x%lx\n",
                 p->pid, fault_va);
          release(&mmap_lock);
          setkilled(p);
          break;
        }
        if ((ma->prot & PROT_WRITE) == 0 && r_scause() == 15) {
          printf("usertrap(): write to read-only page pid=%d, va=0x%lx\n",
                 p->pid, fault_va);
          release(&mmap_lock);
          setkilled(p);
          break;
        }
        if (ma->flags & MAP_ANONYMOUS) {
          int perm = PTE_U | PTE_V;
          if (ma->prot & PROT_READ) perm |= PTE_R;
          if (ma->prot & PROT_WRITE) perm |= PTE_W;
          char* m;
          if ((m = kalloc()) == 0) {
            printf("usertrap(): kalloc failed pid=%d\n", p->pid);
            release(&mmap_lock);
            setkilled(p);
            break;
          }
          memset(m, 0, PGSIZE);
          if (mappages(p->pagetable, va, PGSIZE, (uint64)m, perm) != 0) {
            kfree(m);
            printf("usertrap(): mappages failed (anon) pid=%d\n", p->pid);
            release(&mmap_lock);
            setkilled(p);
            break;
          }
          int new_mmap_top = MMAP_BASE + ma->addr + ma->length;
          p->mmap_top = p->mmap_top > new_mmap_top ? p->mmap_top : new_mmap_top;
          release(&mmap_lock);
          break;
        } else {
          // file-mapped
          struct file *f = ma->f;
          int perm = PTE_U | PTE_V;
          if (ma->prot & PROT_READ) perm |= PTE_R;
          if (ma->prot & PROT_WRITE) perm |= PTE_W;
          int page_offset = ma->offset + (va - (ma->addr + MMAP_BASE));
          int new_mmap_top = MMAP_BASE + ma->addr + ma->length;
          release(&mmap_lock);

          char* m;
          if ((m = kalloc()) == 0) {
            printf("usertrap(): kalloc failed pid=%d\n", p->pid);
            setkilled(p);
            break;
          }
          memset(m, 0, PGSIZE);
          ilock(f->ip);
          if (readi(f->ip, 0, (uint64)m, page_offset, PGSIZE) <= 0) {
            iunlock(f->ip);
            kfree(m);
            printf("usertrap(): readi failed pid=%d\n", p->pid);
            setkilled(p);
            break;
          }
          iunlock(f->ip);
          if (mappages(p->pagetable, va, PGSIZE, (uint64)m, perm) != 0) {
            kfree(m);
            printf("usertrap(): mappages failed (file) pid=%d\n", p->pid);
            setkilled(p);
            break;
          }
          p->mmap_top = p->mmap_top > new_mmap_top ? p->mmap_top : new_mmap_top;
          break;
        }
      }
      if (!found) {
        printf("usertrap(): invalid mmap access pid=%d, va=0x%lx\n", p->pid, fault_va);
        setkilled(p);
      }
    } else {
      // vmfault failed + below mmap_base
      printf("usertrap(): heap page fault failed pid=%d, va=0x%lx\n", p->pid, fault_va);
      setkilled(p);
    }
  } else {
    printf("usertrap(): unexpected scause 0x%lx pid=%d\n", r_scause(), p->pid);
    setkilled(p);
  }

  if(killed(p))
    kexit(-1);

  // give up the CPU if this is a timer interrupt.
  if(which_dev == 2) {
    p->remaintc -= 1000;
    p->runtime += 1000;
    uint64 delta_vr = ((uint64) 1000 * p->inv_weight) >> 22;
    p->vruntime += delta_vr;

    if (p->remaintc <= 0) {
      uint64 delta_deadline = ((uint64)BASE_MTC * p->inv_weight) >> 22;
      p->vdeadline = p->vruntime + delta_deadline;

      p->remaintc = BASE_MTC;
      yield();
    }
  }

  prepare_return();

  // the user page table to switch to, for trampoline.S
  uint64 satp = MAKE_SATP(p->pagetable);

  // return to trampoline.S; satp value in a0.
  return satp;
}

//
// set up trapframe and control registers for a return to user space
//
void
prepare_return(void)
{
  struct proc *p = myproc();

  // we're about to switch the destination of traps from
  // kerneltrap() to usertrap(). because a trap from kernel
  // code to usertrap would be a disaster, turn off interrupts.
  intr_off();

  // send syscalls, interrupts, and exceptions to uservec in trampoline.S
  uint64 trampoline_uservec = TRAMPOLINE + (uservec - trampoline);
  w_stvec(trampoline_uservec);

  // set up trapframe values that uservec will need when
  // the process next traps into the kernel.
  p->trapframe->kernel_satp = r_satp();         // kernel page table
  p->trapframe->kernel_sp = p->kstack + PGSIZE; // process's kernel stack
  p->trapframe->kernel_trap = (uint64)usertrap;
  p->trapframe->kernel_hartid = r_tp();         // hartid for cpuid()

  // set up the registers that trampoline.S's sret will use
  // to get to user space.
  
  // set S Previous Privilege mode to User.
  unsigned long x = r_sstatus();
  x &= ~SSTATUS_SPP; // clear SPP to 0 for user mode
  x |= SSTATUS_SPIE; // enable interrupts in user mode
  w_sstatus(x);

  // set S Exception Program Counter to the saved user pc.
  w_sepc(p->trapframe->epc);
}

// interrupts and exceptions from kernel code go here via kernelvec,
// on whatever the current kernel stack is.
void 
kerneltrap()
{
  int which_dev = 0;
  uint64 sepc = r_sepc();
  uint64 sstatus = r_sstatus();
  uint64 scause = r_scause();
  
  if((sstatus & SSTATUS_SPP) == 0)
    panic("kerneltrap: not from supervisor mode");
  if(intr_get() != 0)
    panic("kerneltrap: interrupts enabled");

  if((which_dev = devintr()) == 0){
    // interrupt or trap from an unknown source
    printf("scause=0x%lx sepc=0x%lx stval=0x%lx\n", scause, r_sepc(), r_stval());
    panic("kerneltrap");
  }

  // give up the CPU if this is a timer interrupt.
  if(which_dev == 2 && myproc() != 0) {
    struct proc *p = myproc();
    p->remaintc -= 1000;
    p->runtime += 1000;
    uint64 delta_vr = ((uint64)1000 * p->inv_weight) >> 22;
    p->vruntime += delta_vr;

    if (p->remaintc <= 0) {
      uint64 delta_deadline = ((uint64)BASE_MTC * p->inv_weight) >> 22;
      p->vdeadline = p->vruntime + delta_deadline;

      p->remaintc = BASE_MTC;
      yield();
    }
  }

  // the yield() may have caused some traps to occur,
  // so restore trap registers for use by kernelvec.S's sepc instruction.
  w_sepc(sepc);
  w_sstatus(sstatus);
}

void
clockintr()
{
  if(cpuid() == 0){
    acquire(&tickslock);
    ticks++;
    wakeup(&ticks);
    release(&tickslock);
  }

  // ask for the next timer interrupt. this also clears
  // the interrupt request. 100000 is about a hundredth
  // of a second.
  // 10만으로 수정.
  // 교안에 tousandth 라고 잘못되어있다.
  w_stimecmp(r_time() + 100000);
}

// check if it's an external interrupt or software interrupt,
// and handle it.
// returns 2 if timer interrupt,
// 1 if other device,
// 0 if not recognized.
int
devintr()
{
  uint64 scause = r_scause();

  if(scause == 0x8000000000000009L){
    // this is a supervisor external interrupt, via PLIC.

    // irq indicates which device interrupted.
    int irq = plic_claim();

    if(irq == UART0_IRQ){
      uartintr();
    } else if(irq == VIRTIO0_IRQ){
      virtio_disk_intr();
    } else if(irq){
      printf("unexpected interrupt irq=%d\n", irq);
    }

    // the PLIC allows each device to raise at most one
    // interrupt at a time; tell the PLIC the device is
    // now allowed to interrupt again.
    if(irq)
      plic_complete(irq);
    return 1;
  } else if(scause == 0x8000000000000005L){
    // timer interrupt.
    clockintr();    
    return 2;
  } else {
    return 0;
  }
}

