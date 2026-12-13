#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
XV6_DIR="${1:-}"

if [[ -z "$XV6_DIR" ]]; then
  for candidate in "$HOME/xv6-riscv" "$HOME/projects/xv6-riscv" "/tmp/xv6-riscv"; do
    if [[ -d "$candidate/kernel" && -d "$candidate/user" ]]; then
      XV6_DIR="$candidate"
      break
    fi
  done
fi

if [[ -z "$XV6_DIR" || ! -d "$XV6_DIR/kernel" || ! -d "$XV6_DIR/user" ]]; then
  echo "ERROR: Could not locate an xv6-riscv source tree."
  echo "Usage: $0 /path/to/xv6-riscv"
  exit 1
fi

echo "Applying B2 syscalls (setprocweight, setmemlimit, settrace) to: $XV6_DIR"

for f in "$XV6_DIR/kernel/proc.h" "$XV6_DIR/kernel/proc.c" \
         "$XV6_DIR/kernel/syscall.h" "$XV6_DIR/kernel/syscall.c" \
         "$XV6_DIR/kernel/sysproc.c" "$XV6_DIR/user/user.h" \
         "$XV6_DIR/user/usys.pl" "$XV6_DIR/Makefile"; do
  if [[ -f "$f" && ! -f "$f.b2bak" ]]; then
    cp "$f" "$f.b2bak"
  fi
done

if ! grep -q "int weight;" "$XV6_DIR/kernel/proc.h"; then
  python3 - "$XV6_DIR/kernel/proc.h" << 'PY'
import sys
path = sys.argv[1]
txt = open(path).read()
target = "struct proc {"
idx = txt.find(target)
if idx != -1:
    brace = txt.find("{", idx)
    insert = "\n  int weight;\n  uint64 mem_limit;\n  int trace_mask;"
    txt = txt[:brace+1] + insert + txt[brace+1:]
    open(path, "w").write(txt)
PY
fi

if ! grep -q "SYS_setprocweight" "$XV6_DIR/kernel/syscall.h"; then
  cat << 'INNER_EOF' >> "$XV6_DIR/kernel/syscall.h"
#define SYS_setprocweight 22
#define SYS_setmemlimit   23
#define SYS_settrace      24
INNER_EOF
fi

cp "$SCRIPT_DIR/elevtest.c" "$XV6_DIR/user/elevtest.c"

if ! grep -q "setprocweight" "$XV6_DIR/user/user.h"; then
  cat << 'INNER_EOF' >> "$XV6_DIR/user/user.h"
int setprocweight(int);
int setmemlimit(uint64);
int settrace(int);
INNER_EOF
fi

if ! grep -q "setprocweight" "$XV6_DIR/user/usys.pl"; then
  cat << 'INNER_EOF' >> "$XV6_DIR/user/usys.pl"
entry("setprocweight");
entry("setmemlimit");
entry("settrace");
INNER_EOF
fi

if ! grep -q "_elevtest" "$XV6_DIR/Makefile"; then
  sed -i 's/\$U\/_echo/\$U\/_echo\n\t\$U\/_elevtest/' "$XV6_DIR/Makefile" || true
fi

if ! grep -q "sys_setprocweight" "$XV6_DIR/kernel/sysproc.c"; then
  cat << 'INNER_EOF' >> "$XV6_DIR/kernel/sysproc.c"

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
INNER_EOF
fi

if ! grep -q "sys_setprocweight" "$XV6_DIR/kernel/syscall.c"; then
  python3 - "$XV6_DIR/kernel/syscall.c" << 'PY'
import sys, re
path = sys.argv[1]
txt = open(path).read()
txt = txt.replace(
    "extern uint64 sys_uptime(void);",
    "extern uint64 sys_uptime(void);\nextern uint64 sys_setprocweight(void);\nextern uint64 sys_setmemlimit(void);\nextern uint64 sys_settrace(void);",
    1
)
m = re.search(r"static\s+uint64\s+\(\*syscalls\[\)\]\(void\)\s*=\s*\{(.*?)\};", txt, re.S)
if m:
    body = m.group(1).rstrip()
    if not body.endswith(","):
        body += ","
    body += "\n[SYS_setprocweight] sys_setprocweight,\n[SYS_setmemlimit]   sys_setmemlimit,\n[SYS_settrace]      sys_settrace,\n"
    txt = txt[:m.start(1)] + body + txt[m.end(1):]
open(path, "w").write(txt)
PY
fi

echo "Done. Review git diff inside $XV6_DIR and run: make qemu"
