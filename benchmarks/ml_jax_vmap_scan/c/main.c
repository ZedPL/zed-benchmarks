/* Reference GCC -O3 C11 implementation for ml_jax_vmap_scan. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { BATCH = 32, DIM = 16, STATE = 32 };
static const double DT = 0.02;

static int64_t round_half_away(double x) {
    return (x >= 0.0) ? (int64_t)(x + 0.5) : -(int64_t)(-x + 0.5);
}

int main(int argc, char **argv) {
    int n_steps = (argc > 1 && atoi(argv[1]) > 0) ? atoi(argv[1]) : 50;

    /* Part A: Batched vmap(grad(f)) gradient descent steps */
    double batch[BATCH][DIM];
    for (int b = 0; b < BATCH; b++) {
        for (int j = 0; j < DIM; j++) {
            batch[b][j] = (double)(((b * 13 + j * 7 + 5) % 31) - 15) * 0.08;
        }
    }
    int vmap_iters = (n_steps / 5 > 1) ? (n_steps / 5) : 1;
    for (int it = 0; it < vmap_iters; it++) {
        for (int b = 0; b < BATCH; b++) {
            for (int j = 0; j < DIM; j++) {
                double x = batch[b][j];
                double dj = x + 0.4 * x * x * x - 0.25;
                batch[b][j] = x - 0.05 * dj;
            }
        }
    }
    double grad_energy = 0.0;
    for (int b = 0; b < BATCH; b++) {
        for (int j = 0; j < DIM; j++) {
            double x = batch[b][j];
            grad_energy += 0.5 * x * x + 0.1 * x * x * x * x - 0.25 * x;
        }
    }

    /* Part B: Diagonal SSM/RNN scan over STATE channels + kinematics */
    double a_diag[STATE], b_diag[STATE], c_diag[STATE], h[STATE];
    for (int i = 0; i < STATE; i++) {
        a_diag[i] = 0.82 + 0.004 * (double)i;
        b_diag[i] = 0.15 - 0.002 * (double)i;
        c_diag[i] = 0.5 + 0.01 * (double)(i % 8);
        h[i] = 0.0;
    }
    double y_sq = 0.0;
    for (int t = 0; t < n_steps; t++) {
        double y = 0.0;
        for (int i = 0; i < STATE; i++) {
            double u = (double)(((t * 17 + i * 11 + 3) % 29) - 14) * 0.05;
            double hi = a_diag[i] * h[i] + b_diag[i] * u;
            h[i] = hi;
            y += c_diag[i] * hi + 0.05 * u;
        }
        y_sq += y * y;
    }
    double pos = 0.0, vel = 0.25;
    for (int t = 0; t < n_steps; t++) {
        double acc = h[t % STATE] * 0.1;
        pos = pos + vel * DT + 0.5 * acc * DT * DT;
        vel = vel + acc * DT;
    }

    uint64_t chk = 1469598103934665603ULL;
    for (int i = 0; i < STATE; i++) {
        int64_t q = round_half_away(h[i] * 1000000.0);
        chk = (chk ^ ((uint64_t)q & 2147483647ULL)) * 1099511628211ULL;
    }
    int64_t qp = round_half_away(pos * 1000000.0);
    uint64_t chk2 = (chk ^ ((uint64_t)qp & 2147483647ULL)) * 1099511628211ULL;

    printf("steps=%d batch=32 state=32 energy=%.6f scan_l2=%.6f pos_m=%.6f chk=%016llx\n",
           n_steps, grad_energy, sqrt(y_sq), pos, (unsigned long long)chk2);
    return 0;
}
