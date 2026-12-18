#define _GNU_SOURCE
#include <errno.h>
#include <linux/perf_event.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int perf_open_hw(uint64_t config, pid_t pid, int group_fd) {
    struct perf_event_attr pe;
    memset(&pe, 0, sizeof(pe));
    pe.type = PERF_TYPE_HARDWARE;
    pe.size = sizeof(pe);
    pe.config = config;
    pe.disabled = (group_fd == -1) ? 1 : 0;
    pe.exclude_kernel = 1;
    pe.exclude_hv = 1;
    pe.inherit = 1;
    pe.enable_on_exec = (group_fd == -1) ? 1 : 0;
    return (int)syscall(__NR_perf_event_open, &pe, pid, -1, group_fd, 0);
}

static uint64_t monotonic_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void run_child(int read_fd, int pin_core0, char **cmd) {
    char go = 0;
    if (read(read_fd, &go, 1) != 1) {
        _exit(127);
    }
    close(read_fd);
    if (pin_core0) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(0, &set);
        if (sched_setaffinity(0, sizeof(set), &set) != 0) {
            perror("sched_setaffinity");
            _exit(126);
        }
    }
    execvp(cmd[0], cmd);
    perror("execvp");
    _exit(127);
}

static int parse_args(int argc, char **argv, int *pin_core0) {
    int arg_idx = 1;
    while (arg_idx < argc && strncmp(argv[arg_idx], "--", 2) == 0) {
        if (strcmp(argv[arg_idx], "--pin-core0") == 0) {
            *pin_core0 = 1;
            arg_idx++;
        } else if (strcmp(argv[arg_idx], "--no-pin") == 0) {
            *pin_core0 = 0;
            arg_idx++;
        } else if (strcmp(argv[arg_idx], "--") == 0) {
            arg_idx++;
            break;
        } else {
            fprintf(stderr, "pmu_run: unknown option %s\n", argv[arg_idx]);
            return -1;
        }
    }
    return (arg_idx < argc) ? arg_idx : -1;
}

static uint64_t read_close_fd(int fd) {
    uint64_t val = 0;
    if (fd >= 0) {
        if (read(fd, &val, sizeof(val)) != (ssize_t)sizeof(val)) {
            val = 0;
        }
        close(fd);
    }
    return val;
}

int main(int argc, char **argv) {
    int pin_core0 = 1;
    int arg_idx = parse_args(argc, argv, &pin_core0);
    if (arg_idx < 0) {
        fprintf(stderr, "Usage: pmu_run [--pin-core0|--no-pin] -- <cmd> [args...]\n");
        return 2;
    }
    const char *req_env = getenv("ZED_BENCH_REQUIRE_PMU");
    int require_pmu = (req_env && strcmp(req_env, "1") == 0);
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        perror("pipe");
        return 1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return 1;
    }
    if (pid == 0) {
        close(pipefd[1]);
        run_child(pipefd[0], pin_core0, &argv[arg_idx]);
    }
    close(pipefd[0]);
    int fd_inst = perf_open_hw(PERF_COUNT_HW_INSTRUCTIONS, pid, -1);
    int fd_cyc = (fd_inst >= 0) ? perf_open_hw(PERF_COUNT_HW_CPU_CYCLES, pid, fd_inst) : -1;
    if ((fd_inst < 0 || fd_cyc < 0) && require_pmu) {
        fprintf(stderr, "pmu_run: perf_event_open failed (errno=%d)\n", errno);
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        return 3;
    }
    if (fd_inst >= 0) {
        ioctl(fd_inst, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP);
    }
    uint64_t t0 = monotonic_ns();
    char go = 1;
    if (write(pipefd[1], &go, 1) != 1) {
        perror("write");
    }
    close(pipefd[1]);
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return 1;
    }
    uint64_t elapsed_ns = monotonic_ns() - t0;
    uint64_t insns = read_close_fd(fd_inst);
    uint64_t cycles = read_close_fd(fd_cyc);
    fprintf(stderr, "PMU\twall_ns=%llu\tinsns=%llu\tcycles=%llu\n",
            (unsigned long long)elapsed_ns,
            (unsigned long long)insns,
            (unsigned long long)cycles);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
