/*
 * float16_quant_gemv - 4-bit / f16 block-quantized GEMV (M = N rows x K = 128 cols,
 * group size 32) portable C11 baseline.
 * Usage: float16_quant_gemv [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MAX_N = 500000,
    K_COLS = 128,
    GROUP_SIZE = 32,
    GROUPS_PER_ROW = 4,
    BYTES_PER_GROUP = 16,
    BYTES_PER_ROW = 64,
    NIBBLE_MASK = 0xF,
    Q4_ZERO_BIAS = 8,
    F16_EXP_BIAS = 15,
    F16_SIGN_BIT = 0x8000,
    F16_EXP_MASK = 0x1F,
    F16_EXP_SHIFT_DIV = 1024,
    F16_MANT_MASK = 0x3FF,
    F16_GEN_EXP_MIN = 10,
    F16_GEN_EXP_SPAN = 9,
    X_GEN_SPAN = 33,
    X_GEN_BIAS = 16,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    X_SEED = 112233445,
    W_SEED = 556677889
};

static const double F16_MANT_DIV_F = 1024.0;
static const double X_STEP_F = 0.0625;
static const double OUT_Q1024_SCALE = 1024.0;
static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

static int64_t next_rng(int64_t *state) {
    *state = (*state * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
    return *state;
}

static uint32_t fnv1a_step(uint32_t h, int64_t v) {
    return (h ^ (uint32_t)(v & 0xFF)) * FNV1A_PRIME_32;
}

static double pow2_f64(int e) {
    double p = 1.0;
    if (e >= 0) {
        for (int i = 0; i < e; ++i) {
            p *= 2.0;
        }
    } else {
        for (int i = 0; i < -e; ++i) {
            p *= 0.5;
        }
    }
    return p;
}

static double decode_f16(uint16_t bits) {
    int sign = bits & F16_SIGN_BIT;
    int exp = (bits / F16_EXP_SHIFT_DIV) & F16_EXP_MASK;
    int mant = bits & F16_MANT_MASK;
    double mag = pow2_f64(exp - F16_EXP_BIAS) * (1.0 + (double)mant / F16_MANT_DIV_F);
    return (sign != 0) ? -mag : mag;
}

static void build_x(double xs[K_COLS]) {
    int64_t r = X_SEED;
    for (int k = 0; k < K_COLS; ++k) {
        int64_t r1 = next_rng(&r);
        xs[k] = (double)((r1 % X_GEN_SPAN) - X_GEN_BIAS) * X_STEP_F;
    }
}

static void build_q4_matrix(int64_t m, uint16_t *scales, uint8_t *qbytes) {
    int64_t r = W_SEED;
    int64_t n_scales = m * GROUPS_PER_ROW;
    for (int64_t i = 0; i < n_scales; ++i) {
        int64_t r1 = next_rng(&r);
        int64_t r2 = next_rng(&r);
        int sign_bit = ((r1 & 1) != 0) ? F16_SIGN_BIT : 0;
        int exp = F16_GEN_EXP_MIN + (int)((r1 / 2) % F16_GEN_EXP_SPAN);
        int mant = (int)(r2 & F16_MANT_MASK);
        scales[i] = (uint16_t)(sign_bit + exp * F16_EXP_SHIFT_DIV + mant);
    }
    int64_t n_bytes = m * BYTES_PER_ROW;
    for (int64_t i = 0; i < n_bytes; ++i) {
        int64_t r1 = next_rng(&r);
        qbytes[i] = (uint8_t)(r1 & 0xFF);
    }
}

static void run_gemv(
    int64_t m,
    const uint16_t *scales,
    const uint8_t *qbytes,
    const double xs[K_COLS],
    int64_t *sum_q_out,
    uint32_t *chk_out
) {
    int64_t sum_q = 0;
    uint32_t chk = FNV1A_OFFSET_32;

    for (int64_t row = 0; row < m; ++row) {
        int64_t r_sc_base = row * GROUPS_PER_ROW;
        int64_t r_qb_base = row * BYTES_PER_ROW;
        double acc = 0.0;
        for (int g = 0; g < GROUPS_PER_ROW; ++g) {
            double scale = decode_f16(scales[r_sc_base + g]);
            int64_t g_qb_base = r_qb_base + g * BYTES_PER_GROUP;
            int g_x_base = g * GROUP_SIZE;
            double gacc = 0.0;
            for (int j = 0; j < BYTES_PER_GROUP; ++j) {
                uint8_t packed = qbytes[g_qb_base + j];
                double w0 = (double)((int)(packed & NIBBLE_MASK) - Q4_ZERO_BIAS);
                double w1 = (double)((int)((packed >> 4) & NIBBLE_MASK) - Q4_ZERO_BIAS);
                gacc = (gacc + w0 * xs[g_x_base + j * 2]) + w1 * xs[g_x_base + j * 2 + 1];
            }
            acc += scale * gacc;
        }
        int64_t q_out = (int64_t)(acc * OUT_Q1024_SCALE);
        sum_q += q_out;
        chk = fnv1a_step(chk, q_out);
    }

    *sum_q_out = sum_q;
    *chk_out = chk;
}

int main(int argc, char **argv) {
    int64_t m = DEFAULT_N;
    if (argc > 1) {
        long long parsed = strtoll(argv[1], NULL, 10);
        if (parsed < 0) {
            parsed = 0;
        }
        if (parsed > MAX_N) {
            parsed = MAX_N;
        }
        m = (int64_t)parsed;
    }

    size_t sc_alloc = (m > 0) ? (size_t)(m * GROUPS_PER_ROW) : 1;
    size_t qb_alloc = (m > 0) ? (size_t)(m * BYTES_PER_ROW) : 1;
    uint16_t *scales = (uint16_t *)malloc(sc_alloc * sizeof(uint16_t));
    uint8_t *qbytes = (uint8_t *)malloc(qb_alloc * sizeof(uint8_t));
    if (!scales || !qbytes) {
        free(scales);
        free(qbytes);
        return 1;
    }

    double xs[K_COLS];
    build_x(xs);
    build_q4_matrix(m, scales, qbytes);

    int64_t sum_q = 0;
    uint32_t chk = 0;
    run_gemv(m, scales, qbytes, xs, &sum_q, &chk);

    printf(
        "rows=%" PRId64 " cols=%d groups=%d sum_q1024=%" PRId64 " chk=%08" PRIx32 "\n",
        m, K_COLS, GROUPS_PER_ROW, sum_q, chk
    );

    free(scales);
    free(qbytes);
    return 0;
}
