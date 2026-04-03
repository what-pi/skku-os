#define BASE_MTC 5000 // milli tick

// Saved registers for kernel context switches.
struct context {
  uint64 ra;
  uint64 sp;

  // callee-saved
  uint64 s0;
  uint64 s1;
  uint64 s2;
  uint64 s3;
  uint64 s4;
  uint64 s5;
  uint64 s6;
  uint64 s7;
  uint64 s8;
  uint64 s9;
  uint64 s10;
  uint64 s11;
};

// Per-CPU state.
struct cpu {
  struct proc *proc;          // The process running on this cpu, or null.
  struct context context;     // swtch() here to enter scheduler().
  int noff;                   // Depth of push_off() nesting.
  int intena;                 // Were interrupts enabled before push_off()?
};

extern struct cpu cpus[NCPU];

// per-process data for the trap handling code in trampoline.S.
// sits in a page by itself just under the trampoline page in the
// user page table. not specially mapped in the kernel page table.
// uservec in trampoline.S saves user registers in the trapframe,
// then initializes registers from the trapframe's
// kernel_sp, kernel_hartid, kernel_satp, and jumps to kernel_trap.
// usertrapret() and userret in trampoline.S set up
// the trapframe's kernel_*, restore user registers from the
// trapframe, switch to the user page table, and enter user space.
// the trapframe includes callee-saved user registers like s0-s11 because the
// return-to-user path via usertrapret() doesn't return through
// the entire kernel call stack.
struct trapframe {
  /*   0 */ uint64 kernel_satp;   // kernel page table
  /*   8 */ uint64 kernel_sp;     // top of process's kernel stack
  /*  16 */ uint64 kernel_trap;   // usertrap()
  /*  24 */ uint64 epc;           // saved user program counter
  /*  32 */ uint64 kernel_hartid; // saved kernel tp
  /*  40 */ uint64 ra;
  /*  48 */ uint64 sp;
  /*  56 */ uint64 gp;
  /*  64 */ uint64 tp;
  /*  72 */ uint64 t0;
  /*  80 */ uint64 t1;
  /*  88 */ uint64 t2;
  /*  96 */ uint64 s0;
  /* 104 */ uint64 s1;
  /* 112 */ uint64 a0;
  /* 120 */ uint64 a1;
  /* 128 */ uint64 a2;
  /* 136 */ uint64 a3;
  /* 144 */ uint64 a4;
  /* 152 */ uint64 a5;
  /* 160 */ uint64 a6;
  /* 168 */ uint64 a7;
  /* 176 */ uint64 s2;
  /* 184 */ uint64 s3;
  /* 192 */ uint64 s4;
  /* 200 */ uint64 s5;
  /* 208 */ uint64 s6;
  /* 216 */ uint64 s7;
  /* 224 */ uint64 s8;
  /* 232 */ uint64 s9;
  /* 240 */ uint64 s10;
  /* 248 */ uint64 s11;
  /* 256 */ uint64 t3;
  /* 264 */ uint64 t4;
  /* 272 */ uint64 t5;
  /* 280 */ uint64 t6;
};

enum procstate { UNUSED, USED, SLEEPING, RUNNABLE, RUNNING, ZOMBIE };

uint64 weights[] = {
    /* 0 */ 88761, 71755, 56483, 46273, 36291,
    /* 5 */ 29154, 23254, 18705, 14949, 11916,
    /* 10 */ 9548, 7620,  6100,  4904,  3906,
    /* 15 */ 3121, 2501,  1991,  1586,  1277,
    /* 20 */ 1024, 820,   655,   526,   423,
    /* 25 */ 335,  272,   215,   172,   137,
    /* 30 */ 110,  87,    70,    56,    45,
    /* 35 */ 36,   29,    23,    18,    15
};

uint64 weight_inv_32[] = {
    /*  0 */      48388U,      59856U,      76039U,      92817U,     118349U,
    /*  5 */     147321U,     184699U,     229617U,     287309U,     360437U,
    /* 10 */     449830U,     563645U,     704094U,     875810U,    1099584U,
    /* 15 */    1376153U,    1717303U,    2157194U,    2708054U,    3363332U,
    /* 20 */    4194304U,    5237774U,    6557213U,    8165351U,   10153581U,
    /* 25 */   12820791U,   15790349U,   19976627U,   24970784U,   31350182U,
    /* 30 */   39045227U,   49367528U,   61356785U,   76695982U,   95443888U,
    /* 35 */  119304694U,  148102586U,  186738043U,  238609722U,  286331153U
};

// Per-process state
struct proc {
  struct spinlock lock;

  // p->lock must be held when using these:
  enum procstate state;        // Process state
  void *chan;                  // If non-zero, sleeping on chan
  int killed;                  // If non-zero, have been killed
  int xstate;                  // Exit status to be returned to parent's wait
  int pid;                     // Process ID

  // wait_lock must be held when using this:
  struct proc *parent;         // Parent process

  // these are private to the process, so p->lock need not be held.
  uint64 kstack;               // Virtual address of kernel stack
  uint64 sz;                   // Size of process memory (bytes)
  pagetable_t pagetable;       // User page table
  struct trapframe *trapframe; // data page for trampoline.S
  struct context context;      // swtch() here to run process
  struct file *ofile[NOFILE];  // Open files
  struct inode *cwd;           // Current directory
  char name[16];               // Process name (debugging)
  int nice;                    // Nice value (default: 20, range: 0~39)
  uint64 weight;               // based on nice
  uint64 inv_weight;           // 2^32 / weight >> 20
  uint64 vruntime;             // calculate while running
  uint64 vdeadline;            // preemption / setnice
  int eligible;                // 1: true / 0: false
  int remaintc;                // milli tick
  uint64 runtime;
};
