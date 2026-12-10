#include "kernel/types.h"
#include "kernel/param.h"
#include "user/user.h"

static struct pinfo table[NPROC];

static void
check(int ok, const char *message)
{
  if (!ok) {
    fprintf(2, "pstest: %s\n", message);
    exit(1);
  }
}

int
main(void)
{
  int gate[2], children[3], me = getpid();
  check(pipe(gate) == 0, "pipe failed");

  for (int i = 0; i < 3; i++) {
    children[i] = fork();
    check(children[i] >= 0, "fork failed");
    if (children[i] == 0) {
      close(gate[1]);
      char byte;
      if (i < 2)
        read(gate[0], &byte, 1);
      exit(0);
    }
  }
  close(gate[0]);

  int found = 0;
  for (int tries = 0; tries < 30; tries++) {
    int n = getprocs(table, NPROC);
    check(n > 3, "missing processes");
    found = 0;
    for (int i = 0; i < n; i++) {
      struct pinfo *p = &table[i];
      for (int j = 0; j < 3; j++) {
        if (p->pid == children[j]) {
          check(p->ppid == me, "wrong PPID");
          if (p->state == (j < 2 ? SLEEPING : ZOMBIE))
            found++;
        }
      }
    }
    if (found == 3)
      break;
    pause(1);
  }
  check(found == 3, "expected two sleeping children and one zombie");
  check(getprocs(table, 1) == 1, "max=1");
  check(getprocs(table, NPROC + 10) >= 4, "large max");
  check(getprocs(0, 0) == 0, "max=0");
  check(getprocs(table, -1) == -1, "negative max");
  check(getprocs(0, 1) == -1, "null buffer");
  check(getprocs((struct pinfo *)-1, 1) == -1, "bad buffer");
  struct pinfo *lazy = (void *)sbrklazy(4096);
  check((void *)lazy != SBRK_ERROR && getprocs(lazy, 1) == 1,
        "lazy buffer");
  check(lazy->pid == 1 && lazy->ppid == 0, "init PID/PPID");

  printf("pstest: parent %d, children %d %d %d\n",
         me, children[0], children[1], children[2]);
  int ps = fork();
  check(ps >= 0, "fork ps failed");
  if (ps == 0) {
    char *args[] = {"ps", 0};
    exec("ps", args);
    exit(1);
  }
  int ps_ok = 0;
  for (int i = 0; i < 2; i++) {
    int status;
    int pid = wait(&status);
    if (pid == ps && status == 0)
      ps_ok = 1;
  }
  close(gate[1]);
  wait(0);
  wait(0);
  check(ps_ok, "ps failed");
  printf("pstest: OK\n");
  exit(0);
}
