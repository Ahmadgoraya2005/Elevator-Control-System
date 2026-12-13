# B2 Custom xv6 System Calls Specification

## 1. Syscall Summary
| Syscall | Number | Owner | Purpose |
| :--- | :--- | :--- | :--- |
| `setprocweight(int weight)` | `22` | Subhan Iqbal (242731) | Sets scheduling weight (`1..100`) on `struct proc` |
| `setmemlimit(uint64 max_bytes)` | `23` | Ahmad Goraya (242716) | Sets per-process memory cap (`max_bytes`) on `struct proc` |
| `settrace(int mask)` | `24` | Jawad Akram (242686) | Sets syscall trace bitmask (`trace_mask`) on `struct proc` |

## 2. Applying to xv6-riscv
```bash
./xv6_syscalls/apply_to_xv6.sh /path/to/xv6-riscv
cd /path/to/xv6-riscv
make qemu
# Inside xv6 shell:
elevtest
