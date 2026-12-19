# SKKU Operating Systems (SWE3004)

- **University:** Sungkyunkwan University (성균관대학교)
- **Semester:** Spring 2026
- **Instructor:** Prof. 서의성
- **Platform:** xv6-riscv

## Projects

| Project | Requirements | Specification |
| --- | --- | --- |
| [P1 — System Call](p1/) | Implement five system calls: `getnice`, `setnice`, `ps`, `meminfo`, and `waitpid`; manage process priorities and report available memory. | [PDF](p1/Project%201_26s.pdf) |
| [P2 — CPU Scheduling](p2/) | Implement EEVDF scheduling with weighted virtual runtime, virtual deadlines, and eligibility; handle preemption, fork, and wake-up, and extend `ps` to report scheduling metrics. | [PDF](p2/Project%202.pdf) |
| [P3 — Virtual Memory](p3/) | Implement `mmap`, `munmap`, `freemem`, and a page fault handler; support file-backed and anonymous mappings, eager and lazy page allocation, and mapping inheritance on fork. | [PDF](p3/Project%203.pdf) |
| [P4 — Page Replacement](p4/) | Implement page-level swap-in and swap-out using a circular LRU list and the clock replacement algorithm; manage swap-space allocation and handle swapped pages during fork and deallocation. | [PDF](p4/Project%204_26s.pdf) |
