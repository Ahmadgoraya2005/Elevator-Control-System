// Reference kernel implementation for setprocweight, setmemlimit, and settrace
// Intended for integration into xv6-riscv (proc.h, proc.c, syscall.h, syscall.c, sysproc.c)

#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "spinlock.h"
#include "proc.h"
#include "syscall.h"

// Expected fields in `struct proc` (kernel/proc.h):
//   int weight;           // scheduling weight (1..100, default 10)
//   uint64 mem_limit;     // max allowed process size in bytes (0 = unlimited)
//   int trace_mask;       // bitmask of syscall numbers to trace

void
b2_init_proc_defaults(struct proc *p)
{
  p->weight = 10;
  p->mem_limit = 0;
  p->trace_mask = 0;
}

void
b2_copy_proc_attrs(struct proc *parent, struct proc *child)
{
  acquire(&parent->lock);
  child->weight = parent->weight;
  child->mem_limit = parent->mem_limit;
  child->trace_mask = parent->trace_mask;
  release(&parent->lock);
}

int
b2_check_mem_limit(struct proc *p, int n)
{
  if (n <= 0 || p->mem_limit == 0) {
    return 0;
  }
  uint64 next_sz = p->sz + (uint64)n;
  if (next_sz < p->sz || next_sz > p->mem_limit) {
    return -1;
  }
  return 0;
}

void
b2_trace_syscall(struct proc *p, int num, const char * const syscalls[], int nsyscalls)
{
  if (num > 0 && num < nsyscalls && syscalls[num] != 0) {
    if (p->trace_mask & (1 << num)) {
      printf("%d: syscall %s -> a0=%d\n", p->pid, syscalls[num], (int)p->trapframe->a0);
    }
  }
}

uint64
sys_setprocweight(void)
{
  int w;
  argint(0, &w);
  if (w < 1 || w > 100) {
    return -1;
  }
  struct proc *p = myproc();
  acquire(&p->lock);
  p->weight = w;
  release(&p->lock);
  return 0;
}

uint64
sys_setmemlimit(void)
{
  uint64 limit;
  argaddr(0, &limit);
  struct proc *p = myproc();
  acquire(&p->lock);
  if (limit > 0 && limit < p->sz) {
    release(&p->lock);
    return -1;
  }
  p->mem_limit = limit;
  release(&p->lock);
  return 0;
}

uint64
sys_settrace(void)
{
  int mask;
  argint(0, &mask);
  struct proc *p = myproc();
  acquire(&p->lock);
  p->trace_mask = mask;
  release(&p->lock);
  return 0;
}
