/* Shared PRNG, checksum, and workload declarations for C11 solver_shootout reference. */
#ifndef SOLVER_COMMON_H
#define SOLVER_COMMON_H

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

#define HASH_MASK UINT64_C(72057594037927935)
#define LCG_MASK  INT64_C(2147483647)
#define LCG_MUL   INT64_C(1103515245)
#define LCG_ADD   INT64_C(12345)

static inline int64_t lcg_next(int64_t s) {
    return (s * LCG_MUL + LCG_ADD) & LCG_MASK;
}

static inline uint64_t mix_hash(uint64_t h, int64_t x) {
    return ((h * UINT64_C(31)) + (uint64_t)x) & HASH_MASK;
}

static inline void print_row(const char *tag, int64_t n, int64_t solved,
                             int64_t ops, uint64_t h) {
    printf("%s n=%" PRId64 " solved=%" PRId64 " ops=%" PRId64 " hash=%" PRIu64 "\n",
           tag, n, solved, ops, h & HASH_MASK);
}

void run_w1_cdcl_sat(int64_t n);
void run_w2_nqueens(int64_t reps);
void run_w3_dlx_sudoku(int64_t n);
void run_w4_simplex_lp(int64_t n);

#endif
