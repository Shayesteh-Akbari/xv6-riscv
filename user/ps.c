#include "kernel/types.h"
#include "kernel/param.h"
#include "user/user.h"

static struct pinfo table[NPROC];

int
main(void)
{
  static const char *states[] = {
    [UNUSED] = "UNUSED",
    [USED] = "USED",
    [SLEEPING] = "SLEEPING",
    [RUNNABLE] = "RUNNABLE",
    [RUNNING] = "RUNNING",
    [ZOMBIE] = "ZOMBIE",
  };

  int n = getprocs(table, NPROC);
  if (n < 0) {
    fprintf(2, "ps: getprocs failed\n");
    exit(1);
  }

  printf("PID\tPPID\tSTATE\t\tSIZE\tQUEUE\tWAIT\tBURST\tCONF\tNAME\n");
  for (int i = 0; i < n; i++) {
    struct pinfo *p = &table[i];
    const char *state = states[p->state];
    printf("%d\t%d\t%s%s%lu\t%d\t%d\t%d\t%d\t%s\n",
           p->pid, p->ppid, state, strlen(state) < 8 ? "\t\t" : "\t",
           p->sz, p->queue, p->wait_ticks, p->burst, p->confidence, p->name);
  }
  exit(0);
}
