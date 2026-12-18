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

static int parse_cpu_mask(const char *spec, cpu_set_t *set) {
    CPU_ZERO(set);
    const char *p = spec;
    while (*p) {
        char *end = NULL;
        long lo = strtol(p, &end, 10);
        if (end == p || lo < 0 || lo >= CPU_SETSIZE) {
            return -1;
        }
        long hi = lo;
        if (*end == '-') {
            p = end + 1;
            hi = strtol(p, &end, 10);
            if (end == p || hi < lo || hi >= CPU_SETSIZE) {
                return -1;
            }
        }
        for (long c = lo; c <= hi; c++) {
            CPU_SET((int)c, set);
        }
        if (*end == ',') {
            p = end + 1;
        } else if (*end == '\0') {
            break;
        } else {
            return -1;
        }
    }
    return CPU_COUNT(set) > 0 ? 0 : -1;
}

int main(int argc, char **argv) {
    int pin_mode = 1;
    const char *cores_spec = "0";
    int arg_idx = 1;

    while (arg_idx < argc && strncmp(argv[arg_idx], "--", 2) == 0) {
        if (strcmp(argv[arg_idx], "--pin-core0") == 0) {
            pin_mode = 1;
            cores_spec = "0";
            arg_idx++;
        } else if (strcmp(argv[arg_idx], "--no-pin") == 0) {
            pin_mode = 0;
            arg_idx++;
        } else if (strcmp(argv[arg_idx], "--cores") == 0 && arg_idx + 1 < argc) {
            pin_mode = 1;
            cores_spec = argv[arg_idx + 1];
            arg_idx += 2;
        } else if (strcmp(argv[arg_idx], "--") == 0) {
            arg_idx++;
            break;
        } else {
            fprintf(stderr, "pmu_run: unknown option %s\n", argv[arg_idx]);
            return 2;
        }
    }
    if (arg_idx >= argc) {
        fprintf(stderr, "Usage: pmu_run [--pin-core0|--no-pin|--cores MASK] -- <cmd> [args...]\n");
        return 2;
    }

    cpu_set_t mask_set;
    if (pin_mode && parse_cpu_mask(cores_spec, &mask_set) != 0) {
        fprintf(stderr, "pmu_run: invalid --cores mask '%s'\n", cores_spec);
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
        char go = 0;
        if (read(pipefd[0], &go, 1) != 1) {
            _exit(127);
        }
        close(pipefd[0]);
        if (pin_mode) {
            if (sched_setaffinity(0, sizeof(mask_set), &mask_set) != 0) {
                perror("sched_setaffinity");
                _exit(126);
            }
        }
        execvp(argv[arg_idx], &argv[arg_idx]);
        perror("execvp");
        _exit(127);
    }

    close(pipefd[0]);
    int fd_inst = perf_open_hw(PERF_COUNT_HW_INSTRUCTIONS, pid, -1);
    int fd_cyc = -1;
    if (fd_inst >= 0) {
        fd_cyc = perf_open_hw(PERF_COUNT_HW_CPU_CYCLES, pid, fd_inst);
    }
    if ((fd_inst < 0 || fd_cyc < 0) && require_pmu) {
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
        fprintf(stderr, "pmu_run: ZED_BENCH_REQUIRE_PMU=1 but zero PMU instructions recorded\n");
        return 3;
    }

    int exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    double wall_ms = (double)(t1 - t0) / 1e6;
    double user_ms = (double)ru.ru_utime.tv_sec * 1e3 + (double)ru.ru_utime.tv_usec / 1e3;
    double sys_ms = (double)ru.ru_stime.tv_sec * 1e3 + (double)ru.ru_stime.tv_usec / 1e3;
    double cpus_util = (wall_ms > 0.0) ? ((user_ms + sys_ms) / wall_ms) : 0.0;
    double ipc = (cyc > 0) ? ((double)inst / (double)cyc) : 0.0;

    fprintf(stderr,
            "PMU_JSON {\"exit_code\":%d,\"cores\":\"%s\",\"pmu_ok\":%d,"
            "\"wall_ms\":%.3f,\"user_ms\":%.3f,\"sys_ms\":%.3f,\"cpus_util\":%.3f,"
            "\"instructions\":%llu,\"cycles\":%llu,\"ipc\":%.4f,\"peak_rss_kb\":%ld}\n",
            exit_code, pin_mode ? cores_spec : "all", pmu_ok,
            wall_ms, user_ms, sys_ms, cpus_util,
            (unsigned long long)inst, (unsigned long long)cyc, ipc, ru.ru_maxrss);
    return exit_code;
}
