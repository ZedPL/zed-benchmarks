/* CLI entrypoint for C11 (-O3 -march=native) solver_shootout reference. */
#include "solver_common.h"
#include <stdlib.h>
#include <string.h>

#ifndef SOLVER_SEPARATE_TU
#include "w1_w2.c"
#include "w3_w4.c"
#endif

static int64_t parse_arg(const char *s, int64_t defv) {
    if (!s || !*s) return defv;
    int64_t v = strtoll(s, NULL, 10);
    return (v > 0) ? v : defv;
}

int main(int argc, char **argv) {
    const char *mode = (argc >= 2) ? argv[1] : "all";
    const char *arg2 = (argc >= 3) ? argv[2] : "";
    if (strcmp(mode, "--test") == 0) {
        run_w1_cdcl_sat(64);
        run_w2_nqueens(2);
        run_w3_dlx_sudoku(4);
        run_w4_simplex_lp(32);
    } else if (strcmp(mode, "w1") == 0) {
        run_w1_cdcl_sat(parse_arg(arg2, 2048));
    } else if (strcmp(mode, "w2") == 0) {
        run_w2_nqueens(parse_arg(arg2, 64));
    } else if (strcmp(mode, "w3") == 0) {
        run_w3_dlx_sudoku(parse_arg(arg2, 32));
    } else if (strcmp(mode, "w4") == 0) {
        run_w4_simplex_lp(parse_arg(arg2, 1024));
    } else {
        run_w1_cdcl_sat(2048);
        run_w2_nqueens(64);
        run_w3_dlx_sudoku(32);
        run_w4_simplex_lp(1024);
    }
    return 0;
}
