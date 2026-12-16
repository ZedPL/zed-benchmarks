/* Coupled 2-mass spring-damper symplectic Euler benchmark (modular C11 baseline). */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_STEPS = 2048,
    IMPULSE_PERIOD = 64,
    PARITY_MOD = 2,
    CHK_MIX_X1 = 131,
    CHK_MIX_X2 = 17,
    CHK_MIX_E = 31,
    CHK_STEP_MUL = 3,
    ZERO_INT = 0,
    ONE_INT = 1
};

static const int64_t CHK_MASK = 0x00FFFFFFFFFFFFFFLL;
static const double DT_S = 0.0078125;       /* 2^-7 s */
static const double HALF = 0.5;
static const double MASS_1_KG = 2.0;
static const double MASS_2_KG = 4.0;
static const double STIFF_1_N_PER_M = 8.0;
static const double STIFF_2_N_PER_M = 4.0;
static const double DAMP_1_N_S_PER_M = 0.25;
static const double DAMP_2_N_S_PER_M = 0.125;
static const double X1_INIT_M = 1.5;
static const double X2_INIT_M = -0.75;
static const double V1_INIT_M_PER_S = 0.5;
static const double V2_INIT_M_PER_S = -0.25;
static const double IMPULSE_M_PER_S = 0.125;
static const double QUANT_SCALE = 1000000.0;

typedef struct {
    double x1;
    double x2;
    double v1;
    double v2;
} SystemState;

typedef struct {
    int64_t checksum;
    int64_t peak_energy_uj;
    int64_t min_energy_uj;
    int64_t final_x1_um;
    int64_t final_x2_um;
    int64_t final_energy_uj;
} SimSummary;

static int64_t quantize_micro(double val) {
    return (int64_t)(val * QUANT_SCALE);
}

static double compute_energy(const SystemState *s) {
    double dx = s->x2 - s->x1;
    double ke = HALF * MASS_1_KG * s->v1 * s->v1 + HALF * MASS_2_KG * s->v2 * s->v2;
    double pe = HALF * STIFF_1_N_PER_M * s->x1 * s->x1 + HALF * STIFF_2_N_PER_M * dx * dx;
    return ke + pe;
}

static SystemState step_system(SystemState s, int64_t step_idx) {
    double dx = s.x2 - s.x1;
    double f1 = -(STIFF_1_N_PER_M * s.x1) + (STIFF_2_N_PER_M * dx) - (DAMP_1_N_S_PER_M * s.v1);
    double f2 = -(STIFF_2_N_PER_M * dx) - (DAMP_2_N_S_PER_M * s.v2);
    double a1 = f1 / MASS_1_KG;
    double a2 = f2 / MASS_2_KG;
    double v1_next = s.v1 + a1 * DT_S;
    double v2_next = s.v2 + a2 * DT_S;
    if ((step_idx % IMPULSE_PERIOD) == ZERO_INT) {
        int64_t block = step_idx / IMPULSE_PERIOD;
        if ((block % PARITY_MOD) == ZERO_INT) {
            v1_next += IMPULSE_M_PER_S;
            v2_next -= IMPULSE_M_PER_S;
        } else {
            v1_next -= IMPULSE_M_PER_S;
            v2_next += IMPULSE_M_PER_S;
        }
    }
    double x1_next = s.x1 + v1_next * DT_S;
    double x2_next = s.x2 + v2_next * DT_S;
    SystemState next = {x1_next, x2_next, v1_next, v2_next};
    return next;
}

static int64_t fold_checksum(int64_t acc, int64_t qx1, int64_t qx2, int64_t qe) {
    int64_t mixed = (acc * CHK_MIX_X1) ^ (qx1 * CHK_MIX_X2) ^ (qe * CHK_MIX_E) ^ (qx2 * CHK_STEP_MUL);
    return mixed & CHK_MASK;
}

static SimSummary run_simulation(int64_t n_steps) {
    SystemState st = {X1_INIT_M, X2_INIT_M, V1_INIT_M_PER_S, V2_INIT_M_PER_S};
    int64_t init_e = quantize_micro(compute_energy(&st));
    int64_t chk = ZERO_INT;
    int64_t peak_e = init_e;
    int64_t min_e = init_e;
    int64_t last_e = init_e;

    for (int64_t i = ZERO_INT; i < n_steps; i++) {
        st = step_system(st, i);
        int64_t qx1 = quantize_micro(st.x1);
        int64_t qx2 = quantize_micro(st.x2);
        int64_t qe = quantize_micro(compute_energy(&st));
        chk = fold_checksum(chk, qx1, qx2, qe);
        if (qe > peak_e) {
            peak_e = qe;
        }
        if (qe < min_e) {
            min_e = qe;
        }
        last_e = qe;
    }

    SimSummary out;
    out.checksum = chk;
    out.peak_energy_uj = peak_e;
    out.min_energy_uj = min_e;
    out.final_x1_um = quantize_micro(st.x1);
    out.final_x2_um = quantize_micro(st.x2);
    out.final_energy_uj = last_e;
    return out;
}

static int64_t parse_steps(int argc, char **argv) {
    if (argc <= ONE_INT) {
        return DEFAULT_STEPS;
    }
    int64_t val = strtoll(argv[ONE_INT], NULL, 10);
    if (val <= ZERO_INT) {
        return DEFAULT_STEPS;
    }
    return val;
}

int main(int argc, char **argv) {
    int64_t n_steps = parse_steps(argc, argv);
    SimSummary res = run_simulation(n_steps);
    printf(
        "steps=%lld chk=%lld peak_uj=%lld min_uj=%lld x1_um=%lld x2_um=%lld e_uj=%lld\n",
        (long long)n_steps,
        (long long)res.checksum,
        (long long)res.peak_energy_uj,
        (long long)res.min_energy_uj,
        (long long)res.final_x1_um,
        (long long)res.final_x2_um,
        (long long)res.final_energy_uj);
    return ZERO_INT;
}
