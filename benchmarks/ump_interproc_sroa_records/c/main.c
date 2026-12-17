/*
 * ump_interproc_sroa_records - UMP-3A (Inter-Procedural Record/Tuple SROA)
 * C11 baseline.
 *
 * Idiomatic modular C baseline: 4-field Body struct passed and returned by
 * value across static helper stages inside an N-step fixed-point integrator.
 *
 * Usage: ump_interproc_sroa_records [N] (default N = 100000)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 100000,
    MIN_N = 16,
    MAX_N = 10000000,
    INIT_X = 100,
    INIT_Y = 200,
    INIT_VX = 15,
    INIT_VY = 25,
    ACC_X_MUL = 13,
    ACC_X_ADD = 7,
    ACC_X_MOD = 31,
    ACC_Y_MUL = 17,
    ACC_Y_ADD = 11,
    ACC_Y_MOD = 29,
    VEL_MOD = 65536,
    DRAG_DIV = 64,
    POS_MOD = 1000003
};

typedef struct {
    int64_t x;
    int64_t y;
    int64_t vx;
    int64_t vy;
} Body;

static Body apply_accel(Body b, int64_t step) {
    const int64_t ax = (step * ACC_X_MUL + ACC_X_ADD) % ACC_X_MOD;
    const int64_t ay = (step * ACC_Y_MUL + ACC_Y_ADD) % ACC_Y_MOD;
    Body out = {b.x, b.y, (b.vx + ax) % VEL_MOD, (b.vy + ay) % VEL_MOD};
    return out;
}

static Body apply_drag(Body b) {
    Body out = {b.x, b.y, b.vx - b.vx / DRAG_DIV, b.vy - b.vy / DRAG_DIV};
    return out;
}

static Body integrate_pos(Body b) {
    Body out = {(b.x + b.vx) % POS_MOD, (b.y + b.vy) % POS_MOD, b.vx, b.vy};
    return out;
}

static Body step_body(Body b, int64_t step) {
    return integrate_pos(apply_drag(apply_accel(b, step)));
}

static Body run_pipeline(int64_t n) {
    Body state = {INIT_X, INIT_Y, INIT_VX, INIT_VY};
    for (int64_t i = 0; i < n; ++i) {
        state = step_body(state, i);
    }
    return state;
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : (long)DEFAULT_N;
    if (raw < (long)MIN_N) {
        raw = (long)MIN_N;
    }
    if (raw > (long)MAX_N) {
        raw = (long)MAX_N;
    }
    const int64_t n = (int64_t)raw;
    const Body b = run_pipeline(n);
    printf("n=%" PRId64 " x=%" PRId64 " y=%" PRId64 " vx=%" PRId64
           " vy=%" PRId64 "\n",
           n, b.x, b.y, b.vx, b.vy);
    return 0;
}
