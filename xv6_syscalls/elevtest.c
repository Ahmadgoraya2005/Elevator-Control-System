#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  (void)argc;
  (void)argv;

  printf("elevtest: starting B2 custom xv6 syscall verification\n");

  // 1. Test setprocweight valid & invalid inputs
  if (setprocweight(25) != 0) {
    printf("FAIL: setprocweight(25) returned non-zero\n");
    exit(1);
  }
  if (setprocweight(0) == 0 || setprocweight(101) == 0) {
    printf("FAIL: setprocweight accepted out-of-range weight\n");
    exit(1);
  }
  printf("PASS: setprocweight\n");

  // 2. Test settrace with getpid()
  if (settrace(1 << SYS_getpid) != 0) {
    printf("FAIL: settrace failed\n");
    exit(1);
  }
  int pid = getpid();
  printf("PASS: settrace (pid=%d)\n", pid);
  settrace(0);

  // 3. Test setmemlimit enforcement on sbrk
  uint64 cur = (uint64)sbrk(0);
  if (setmemlimit(cur + 4096) != 0) {
    printf("FAIL: setmemlimit failed\n");
    exit(1);
  }
  void *ok_ptr = sbrk(4096);
  if (ok_ptr == (void*)-1) {
    printf("FAIL: expected 4096-byte sbrk within limit to succeed\n");
    exit(1);
  }
  void *denied_ptr = sbrk(4096);
  if (denied_ptr != (void*)-1) {
    printf("FAIL: expected sbrk exceeding mem_limit to fail\n");
    exit(1);
  }
  setmemlimit(0);
  printf("PASS: setmemlimit\n");

  printf("ALL B2 XV6 SYSCALL TESTS PASSED\n");
  exit(0);
}
