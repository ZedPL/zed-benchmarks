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
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    int exit_code;
    int pmu_ok;
    double wall_ms;
    uint64_t inst;
    uint64_t cyc;
    long peak_rss_kb;
} PmuSample;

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

static int parse_opts(int argc, char **argv, int *pin_core0) {
    int idx = 1;
    while (idx < argc && strncmp(argv[idx], "--", 2) == 0) {
        if (strcmp(argv[idx], "--pin-core0") == 0) {
            *pin_core0 = 1;
            idx++;
        } else if (strcmp(argv[idx], "--no-pin") == 0) {
            *pin_core0 = 0;
            idx++;
        } else if (strcmp(argv[idx], "--") == 0) {
            idx++;
            break;
        } else {
            fprintf(stderr, "pmu_run: unknown option %s\n", argv[idx]);
            return -1;
        }
    }
    return idx;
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

static int collect_child(pid_t pid, int pipe_w, int fd_inst, int fd_cyc,
                         int require_pmu, PmuSample *out) {
    if (fd_inst >= 0) {
        ioctl(fd_inst, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP);
    }
    uint64_t t0 = monotonic_ns();
    char go = 1;
    if (write(pipe_w, &go, 1) != 1) {
        perror("write");
    }
    close(pipe_w);

    int status = 0;
    struct rusage ru;
    memset(&ru, 0, sizeof(ru));
    if (wait4(pid, &status, 0, &ru) < 0) {
        perror("wait4");
        return 1;
    }
    uint64_t t1 = monotonic_ns();

    uint64_t inst = 0;
    uint64_t cyc = 0;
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
    if (require_pmu && !pmu_ok) {
        fprintf(stderr, "pmu_run: zero PMU instructions recorded\n");
        return 3;
    }
    out->exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    out->pmu_ok = pmu_ok;
    out->wall_ms = (double)(t1 - t0) / 1e6;
    out->inst = inst;
    out->cyc = cyc;
    out->peak_rss_kb = ru.ru_maxrss;
    return 0;
}

int main(int argc, char **argv) {
    int pin_core0 = 1;
    int arg_idx = parse_opts(argc, argv, &pin_core0);
    if (arg_idx < 0 || arg_idx >= argc) {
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
        exec_child(pipefd[0], pin_core0, &argv[arg_idx]);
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
    PmuSample s;
    int err = collect_child(pid, pipefd[1], fd_inst, fd_cyc, require_pmu, &s);
    if (err != 0) return err;
    double ipc = (s.cyc > 0) ? ((double)s.inst / (double)s.cyc) : 0.0;
    fprintf(stderr,
            "PMU_JSON {\"exit_code\":%d,\"pin_core0\":%d,\"pmu_ok\":%d,"
            "\"wall_ms\":%.3f,\"instructions\":%llu,\"cycles\":%llu,"
            "\"ipc\":%.4f,\"peak_rss_kb\":%ld}\n",
            s.exit_code, pin_core0, s.pmu_ok, s.wall_ms,
            (unsigned long long)s.inst, (unsigned long long)s.cyc, ipc, s.peak_rss_kb);
    return s.exit_code;
}
