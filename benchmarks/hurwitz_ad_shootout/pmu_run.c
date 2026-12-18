#define _GNU_SOURCE
#include <errno.h>
#include <linux/perf_event.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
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

static void exec_child(int read_fd, int pin_core0, char **cmd) {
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

static int wait_and_report(pid_t pid, int fd_inst, int fd_cyc, int pin_core0, int req_pmu, uint64_t t0) {
    int status = 0;
    struct rusage ru;
    memset(&ru, 0, sizeof(ru));
    if (wait4(pid, &status, 0, &ru) < 0) {
        perror("wait4");
        return 1;
    }
    uint64_t t1 = monotonic_ns();
    uint64_t inst = 0, cyc = 0;
    int pmu_ok = 0;
    if (fd_inst >= 0 && fd_cyc >= 0) {
        ioctl(fd_inst, PERF_EVENT_IOC_DISABLE, PERF_IOC_FLAG_GROUP);
        ssize_t r1 = read(fd_inst, &inst, sizeof(inst));
        ssize_t r2 = read(fd_cyc, &cyc, sizeof(cyc));
        if (r1 == (ssize_t)sizeof(inst) && r2 == (ssize_t)sizeof(cyc) && inst > 0) {
            pmu_ok = 1;
        }
    }
    if (fd_cyc >= 0) close(fd_cyc);
    if (fd_inst >= 0) close(fd_inst);
    if (req_pmu && !pmu_ok) {
        fprintf(stderr, "pmu_run: ZED_BENCH_REQUIRE_PMU=1 but zero PMU instructions recorded\n");
        return 3;
    }
    int exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    double wall_ms = (double)(t1 - t0) / 1e6;
    double ipc = (cyc > 0) ? ((double)inst / (double)cyc) : 0.0;
    fprintf(stderr,
            "PMU_JSON {\"exit_code\":%d,\"pin_core0\":%d,\"pmu_ok\":%d,"
            "\"wall_ms\":%.3f,\"instructions\":%llu,\"cycles\":%llu,"
            "\"ipc\":%.4f,\"peak_rss_kb\":%ld}\n",
            exit_code, pin_core0, pmu_ok, wall_ms,
            (unsigned long long)inst, (unsigned long long)cyc, ipc, ru.ru_maxrss);
    return exit_code;
}

int main(int argc, char **argv) {
    int pin_core0 = 1;
    int arg_idx = 1;
    while (arg_idx < argc && strncmp(argv[arg_idx], "--", 2) == 0) {
        if (strcmp(argv[arg_idx], "--pin-core0") == 0) {
            pin_core0 = 1;
            arg_idx++;
        } else if (strcmp(argv[arg_idx], "--no-pin") == 0) {
            pin_core0 = 0;
            arg_idx++;
        } else if (strcmp(argv[arg_idx], "--") == 0) {
            arg_idx++;
            break;
        } else {
            fprintf(stderr, "pmu_run: unknown option %s\n", argv[arg_idx]);
            return 2;
        }
    }
    if (arg_idx >= argc) {
        fprintf(stderr, "Usage: pmu_run [--pin-core0|--no-pin] -- <cmd> [args...]\n");
        return 2;
    }
    const char *req_env = getenv("ZED_BENCH_REQUIRE_PMU");
    int req_pmu = (req_env && strcmp(req_env, "1") == 0);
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
        exec_child(pipefd[0], pin_core0, &argv[arg_idx]);
    }
    close(pipefd[0]);
    int fd_inst = perf_open_hw(PERF_COUNT_HW_INSTRUCTIONS, pid, -1);
    int fd_cyc = (fd_inst >= 0) ? perf_open_hw(PERF_COUNT_HW_CPU_CYCLES, pid, fd_inst) : -1;
    if ((fd_inst < 0 || fd_cyc < 0) && req_pmu) {
        fprintf(stderr, "pmu_run: ZED_BENCH_REQUIRE_PMU=1 but perf_event_open failed (errno=%d)\n", errno);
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
    return wait_and_report(pid, fd_inst, fd_cyc, pin_core0, req_pmu, t0);
}
