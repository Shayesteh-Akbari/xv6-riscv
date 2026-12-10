#include "kernel/types.h"
#include "kernel/param.h"
#include "user/user.h"

#define AGE_TICKS 800

static struct pinfo table[NPROC];

static void
check(int ok, const char *message)
{
  if (!ok) {
    fprintf(2, "mlfqtest: %s\n", message);
    exit(1);
  }
}

static void
spin(int ticks)
{
  uint start = uptime();
  while ((uint)uptime() - start < ticks)
    asm volatile("nop");
}

static void
clock_steps(int fd, char mark, int steps)
{
  for (int i = 0; i < steps; i++) {
    spin(1);
    check(write(fd, &mark, 1) == 1, "write failed");
  }
}

static struct pinfo *
lookup(int pid)
{
  int n = getprocs(table, NPROC);
  for (int i = 0; i < n; i++)
    if (table[i].pid == pid)
      return &table[i];
  return 0;
}

static void
check_queue(int pid, int queue)
{
  struct pinfo *p = lookup(pid);
  check(p && p->queue == queue, "wrong queue");
}

static void
reap(int count)
{
  while (count-- > 0) {
    int status;
    check(wait(&status) > 0 && status == 0, "child failed");
  }
}

static void
runps(void)
{
  char *args[] = {"ps", 0};
  exec("ps", args);
  check(0, "exec ps failed");
}

static void
check_shell(void)
{
  int n = getprocs(table, NPROC);
  int seen = 0;
  for (int i = 0; i < n; i++) {
    struct pinfo *p = &table[i];
    if (p->pid == 1 || (p->ppid == 1 && strcmp(p->name, "sh") == 0)) {
      check(p->queue == 1, "init or shell outside queue 1");
      seen++;
    }
  }
  check(seen >= 2, "init or shell missing");
}

static void
smoke(void)
{
  for (int i = 0; i < 3; i++) {
    int pid = fork();
    check(pid >= 0, "fork failed");
    if (pid == 0) {
      check_queue(getpid(), 3);
      if (i == 0)
        spin(5);
      else
        pause(i + 1);
      exit(0);
    }
  }
  reap(3);
  printf("mlfqtest: CPU and sleeping children completed\n");
}

// One CPU is required so the parent can occupy it while the children age.
static void
check_fcfs(void)
{
  int fd[2];
  check(pipe(fd) == 0, "pipe failed");

  for (int i = 0; i < 2; i++) {
    int pid = fork();
    check(pid >= 0, "fork failed");
    if (pid == 0) {
      close(fd[0]);
      check_queue(getpid(), 3);
      clock_steps(fd[1], 'A' + i, 3);
      exit(0);
    }
    check_queue(pid, 3);
  }
  close(fd[1]);
  for (int i = 0; i < 6; i++) {
    char mark;
    check(read(fd[0], &mark, 1) == 1 && mark == (i < 3 ? 'A' : 'B'),
          "FCFS did not finish the first CPU burst before the second");
  }
  close(fd[0]);
  reap(2);
  printf("mlfqtest: FCFS order AAABBB\n");
}

static void
check_sjf(void)
{
  int fd[2], pid[2];
  check(pipe(fd) == 0, "pipe failed");

  for (int i = 0; i < 2; i++) {
    pid[i] = fork();
    check(pid[i] >= 0, "fork failed");
    if (pid[i] == 0) {
      close(fd[0]);
      check_queue(getpid(), 2);
      clock_steps(fd[1], i == 0 ? 'L' : 'S', i == 0 ? 1 : 8);
      exit(0);
    }
    struct pinfo *p = lookup(pid[i]);
    check(p && p->queue == 3 && p->burst == 2 && p->confidence == 50,
          "wrong initial scheduling parameters");
    check(setsjf(pid[i], i == 0 ? 20 : 2, 100) == 0, "setsjf failed");
  }
  check(setsjf(-1, 2, 50) == -1 && setsjf(pid[0], 0, 50) == -1 &&
        setsjf(pid[0], 2, 101) == -1, "setsjf accepted invalid arguments");

  spin(AGE_TICKS - 5);
  check_queue(pid[0], 3);
  check_queue(pid[1], 3);
  spin(10);
  check_queue(pid[0], 2);
  check_queue(pid[1], 2);
  printf("mlfqtest: both waiting children moved from queue 3 to queue 2\n");

  close(fd[1]);
  for (int i = 0; i < 9; i++) {
    char mark;
    check(read(fd[0], &mark, 1) == 1 && mark == (i < 8 ? 'S' : 'L'),
          "SJF did not prefer the shorter burst");
  }
  close(fd[0]);
  reap(2);
  printf("mlfqtest: SJF order SSSSSSSSL (confidence 100)\n");
}

static void
check_aging_to_rr(void)
{
  int pid[2];
  for (int i = 0; i < 2; i++) {
    pid[i] = fork();
    check(pid[i] >= 0, "fork failed");
    if (pid[i] == 0) {
      struct pinfo *p = lookup(getpid());
      check(p && p->queue == 1 && p->wait_ticks == 0,
            "dispatch did not reset the wait counter");
      spin(i == 0 ? 12 : 16);
      if (i == 0)
        runps();
      exit(0);
    }
    check_queue(pid[i], 3);
  }

  spin(2 * AGE_TICKS + 5);
  check_queue(pid[0], 1);
  check_queue(pid[1], 1);
  printf("mlfqtest: queue 2 to queue 1, PIDs %d and %d\n", pid[0], pid[1]);
  reap(2);
}

int
main(int argc, char **argv)
{
  if (argc > 2 || (argc == 2 && strcmp(argv[1], "smoke") != 0)) {
    fprintf(2, "usage: mlfqtest [smoke]\n");
    exit(1);
  }
  check_queue(getpid(), 3);
  check_shell();
  int ps = fork();
  check(ps >= 0, "fork ps failed");
  if (ps == 0)
    runps();
  reap(1);

  smoke();
  if (argc == 1) {
    check_fcfs();
    check_sjf();
    check_aging_to_rr();
  }

  printf("mlfqtest: OK\n");
  exit(0);
}