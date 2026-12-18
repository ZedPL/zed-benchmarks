/*
 * Core-0 Hardware-PMU benchmark runner using Linux perf_event_open.
 *
 * Usage: pmu_run <reps> <binary> [args...]
 * Pins child execution to Core 0 and reports median wall ms, retired
 * hardware instructions, CPU cycles, and IPC across <reps> runs.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <inttypes.h>
#include <linux/perf_event.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef struct {
  double ms;
  uint64_t insns;
  uint64_t cycles;
} Sample;

static long perf_open_hw(uint64_t config, int group_fd) {
  struct perf_event_attr pe;
  memset(&pe, 0, sizeof(pe));
  pe.type = PERF_TYPE_HARDWARE;
  pe.size = sizeof(pe);
  pe.config = config;
  pe.disabled = 1;
  pe.exclude_kernel = 1;
  pe.exclude_hv = 1;
  pe.inherit = 1;
  pe.enable_on_exec = 1;
  return syscall(__NR_perf_event_open, &pe, 0, -1, group_fd, 0);
}

static int cmp_u64(const void *a, const void *b) {
  uint64_t x = *(const uint64_t *)a;
  uint64_t y = *(const uint64_t *)b;
  return (x > y) - (x < y);
}

static int cmp_dbl(const void *a, const void *b) {
  double x = *(const double *)a;
  double y = *(const double *)b;
  return (x > y) - (x < y);
}

static Sample run_once(char **argv) {
  Sample s = {0.0, 0, 0};
  int fd_ins = (int)perf_open_hw(PERF_COUNT_HW_INSTRUCTIONS, -1);
  int fd_cyc = (int)perf_open_hw(PERF_COUNT_HW_CPU_CYCLES, fd_ins);
  if (fd_ins < 0 || fd_cyc < 0) {
    fprintf(stderr, "perf_event_open failed: %s\n", strerror(errno));
    exit(2);
  }
  ioctl(fd_ins, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP);

  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);

  pid_t pid = fork();
  if (pid == 0) {
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(0, &set);
    sched_setaffinity(0, sizeof(set), &set);
    freopen("/dev/null", "w", stdout);
    execv(argv[0], argv);
    _exit(127);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  clock_gettime(CLOCK_MONOTONIC, &t1);

  ioctl(fd_ins, PERF_EVENT_IOC_DISABLE, PERF_IOC_FLAG_GROUP);
  if (read(fd_ins, &s.insns, sizeof(s.insns)) != (ssize_t)sizeof(s.insns)) {
    s.insns = 0;
  }
  if (read(fd_cyc, &s.cycles, sizeof(s.cycles)) != (ssize_t)sizeof(s.cycles)) {
    s.cycles = 0;
  }
  close(fd_cyc);
  close(fd_ins);

  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    fprintf(stderr, "child failed with status %d\n", status);
    exit(3);
  }
  s.ms = ((double)(t1.tv_sec - t0.tv_sec) * 1e3) + ((double)(t1.tv_nsec - t0.tv_nsec) * 1e-6);
  return s;
}

int main(int argc, char **argv) {
  if (argc < 3) {
    fprintf(stderr, "usage: %s <reps> <binary> [args...]\n", argv[0]);
    return 1;
  }
  int reps = atoi(argv[1]);
  if (reps < 1) {
    reps = 1;
  }
  if (reps > 31) {
    reps = 31;
  }

  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(0, &set);
  sched_setaffinity(0, sizeof(set), &set);

  double ms_arr[31];
  uint64_t ins_arr[31];
  uint64_t cyc_arr[31];

  for (int i = 0; i < reps; ++i) {
    Sample s = run_once(&argv[2]);
    ms_arr[i] = s.ms;
    ins_arr[i] = s.insns;
    cyc_arr[i] = s.cycles;
  }
  qsort(ms_arr, (size_t)reps, sizeof(double), cmp_dbl);
  qsort(ins_arr, (size_t)reps, sizeof(uint64_t), cmp_u64);
  qsort(cyc_arr, (size_t)reps, sizeof(uint64_t), cmp_u64);

  int mid = reps / 2;
  double ipc = (cyc_arr[mid] > 0) ? ((double)ins_arr[mid] / (double)cyc_arr[mid]) : 0.0;
  printf("median_ms=%.3f insns=%" PRIu64 " cycles=%" PRIu64 " ipc=%.2f\n",
         ms_arr[mid], ins_arr[mid], cyc_arr[mid], ipc);
  return 0;
}
