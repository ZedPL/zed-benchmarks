/* C11 (-O3 -march=native) reference for W3 (DLX Sudoku) and W4 (Simplex LP). */
#include "solver_common.h"
#include <string.h>

#define DLX_NCOLS 324
#define DLX_MAX_NODES 3250

typedef struct {
    int l[DLX_MAX_NODES];
    int r[DLX_MAX_NODES];
    int u[DLX_MAX_NODES];
    int d[DLX_MAX_NODES];
    int col[DLX_MAX_NODES];
    int row_id[DLX_MAX_NODES];
    int sz[DLX_MAX_NODES];
    int cnt;
    int64_t steps;
} Dlx;

static const char *PUZZLES[4] = {
    "800000000003600000070090200050007000000045700000100030001000068008500010090000400",
    "100007090030020008009600500005300900010080002600004000300000010040000007007000300",
    "000000010400000000020000000000050407008000300001090000300400200050100000000806000",
    "000801000000000043500000000000070800000000100020030000600000075003400000000200600",
};

static void dlx_init(Dlx *m) {
    memset(m, 0, sizeof(*m));
    for (int i = 0; i <= DLX_NCOLS; i++) {
        m->l[i] = (i == 0) ? DLX_NCOLS : (i - 1);
        m->r[i] = (i == DLX_NCOLS) ? 0 : (i + 1);
        m->u[i] = i;
        m->d[i] = i;
        m->col[i] = i;
        m->row_id[i] = -1;
        m->sz[i] = 0;
    }
    m->cnt = DLX_NCOLS + 1;
    m->steps = 0;
}

static void dlx_add_row(Dlx *m, int rid, int c0, int c1, int c2, int c3) {
    int cs[4] = {c0, c1, c2, c3};
    int n0 = m->cnt;
    int ns[4] = {n0, n0 + 1, n0 + 2, n0 + 3};
    for (int k = 0; k < 4; k++) {
        int nd = ns[k];
        int c = cs[k];
        int up_c = m->u[c];
        m->l[nd] = ns[(k + 3) & 3];
        m->r[nd] = ns[(k + 1) & 3];
        m->u[nd] = up_c;
        m->u[c] = nd;
        m->d[up_c] = nd;
        m->d[nd] = c;
        m->col[nd] = c;
        m->row_id[nd] = rid;
        m->sz[c]++;
    }
    m->cnt = n0 + 4;
}

static void dlx_cover(Dlx *m, int c) {
    m->r[m->l[c]] = m->r[c];
    m->l[m->r[c]] = m->l[c];
    for (int i = m->d[c]; i != c; i = m->d[i]) {
        for (int j = m->r[i]; j != i; j = m->r[j]) {
            m->d[m->u[j]] = m->d[j];
            m->u[m->d[j]] = m->u[j];
            m->sz[m->col[j]]--;
        }
    }
    m->steps++;
}

static void dlx_uncover(Dlx *m, int c) {
    for (int i = m->u[c]; i != c; i = m->u[i]) {
        for (int j = m->l[i]; j != i; j = m->l[j]) {
            m->sz[m->col[j]]++;
            m->d[m->u[j]] = j;
            m->u[m->d[j]] = j;
        }
    }
    m->r[m->l[c]] = c;
    m->l[m->r[c]] = c;
}

static int dlx_search(Dlx *m, int sol[81], int depth) {
    if (m->r[0] == 0) return depth;
    int best_c = m->r[0];
    int best_s = 1000000;
    for (int c = m->r[0]; c != 0; c = m->r[c]) {
        if (m->sz[c] < best_s) {
            best_s = m->sz[c];
            best_c = c;
        }
    }
    if (best_s == 0) return -1;
    dlx_cover(m, best_c);
    for (int r = m->d[best_c]; r != best_c; r = m->d[r]) {
        for (int j = m->r[r]; j != r; j = m->r[j]) {
            dlx_cover(m, m->col[j]);
        }
        sol[depth] = m->row_id[r];
        int res = dlx_search(m, sol, depth + 1);
        if (res >= 0) return res;
        for (int j = m->l[r]; j != r; j = m->l[j]) {
            dlx_uncover(m, m->col[j]);
        }
    }
    dlx_uncover(m, best_c);
    return -1;
}

void run_w3_dlx_sudoku(int64_t n) {
    int64_t solved = 0;
    int64_t steps = 0;
    uint64_t h = 31;
    Dlx m;
    int sol[81];
    for (int64_t i = 0; i < n; i++) {
        const char *puz = PUZZLES[i % 4];
        dlx_init(&m);
        for (int cell = 0; cell < 81; cell++) {
            int rr = cell / 9;
            int cc = cell % 9;
            int box = (rr / 3) * 3 + (cc / 3);
            int clue = puz[cell] - '0';
            int ds = (clue >= 1 && clue <= 9) ? (clue - 1) : 0;
            int de = (clue >= 1 && clue <= 9) ? clue : 9;
            for (int dg = ds; dg < de; dg++) {
                dlx_add_row(&m, cell * 9 + dg, 1 + cell, 82 + rr * 9 + dg,
                            163 + cc * 9 + dg, 244 + box * 9 + dg);
            }
        }
        int len = dlx_search(&m, sol, 0);
        int ok = (len == 81);
        uint64_t sh = 0;
        if (ok) {
            int grid[81] = {0};
            for (int k = 0; k < 81; k++) {
                grid[sol[k] / 9] = (sol[k] % 9) + 1;
            }
            for (int k = 0; k < 81; k++) sh = mix_hash(sh, grid[k]);
        }
        solved += ok;
        steps += m.steps;
        h = mix_hash(mix_hash(h, (int64_t)sh), m.steps);
    }
    print_row("w3_dlx_sudoku", n, solved, steps, h);
}

#define LP_M 8
#define LP_K 8
#define LP_COLS 17
#define LP_ROWS 9
#define LP_EPS 1.0e-9
#define LP_MAX_PIVOTS 64

static void build_tableau(int64_t inst, double tab[LP_ROWS * LP_COLS]) {
    int64_t s = (INT64_C(1357911) + inst * INT64_C(265443576)) & LCG_MASK;
    for (int r = 0; r < LP_M; r++) {
        for (int c = 0; c < LP_COLS; c++) {
            if (c < LP_K) {
                s = lcg_next(s);
                tab[r * LP_COLS + c] = (double)(1 + ((s / 32) % 9));
            } else if (c < LP_K + LP_M) {
                tab[r * LP_COLS + c] = (c - LP_K == r) ? 1.0 : 0.0;
            } else {
                s = lcg_next(s);
                tab[r * LP_COLS + c] = (double)(20 + ((s / 32) % 61));
            }
        }
    }
    for (int c = 0; c < LP_COLS; c++) {
        if (c < LP_K) {
            s = lcg_next(s);
            tab[LP_M * LP_COLS + c] = -(double)(1 + ((s / 32) % 15));
        } else {
            tab[LP_M * LP_COLS + c] = 0.0;
        }
    }
}

static void solve_lp_one(int64_t inst, int *ok_out, int64_t *pivs_out,
                         int64_t *scaled_out) {
    double tab[LP_ROWS * LP_COLS];
    build_tableau(inst, tab);
    int64_t pivs = 0;
    int ok = 0;
    while (pivs < LP_MAX_PIVOTS) {
        int enter = -1;
        for (int c = 0; c < LP_M + LP_K; c++) {
            if (tab[LP_M * LP_COLS + c] < -LP_EPS) {
                enter = c;
                break;
            }
        }
        if (enter < 0) {
            ok = 1;
            break;
        }
        int leave = -1;
        double best_ratio = 1.0e300;
        for (int r = 0; r < LP_M; r++) {
            double a = tab[r * LP_COLS + enter];
            if (a > LP_EPS) {
                double ratio = tab[r * LP_COLS + LP_COLS - 1] / a;
                if (leave < 0 || ratio < best_ratio - 1.0e-12) {
                    leave = r;
                    best_ratio = ratio;
                }
            }
        }
        if (leave < 0) break;
        double inv_p = 1.0 / tab[leave * LP_COLS + enter];
        for (int c = 0; c < LP_COLS; c++) tab[leave * LP_COLS + c] *= inv_p;
        for (int r = 0; r < LP_ROWS; r++) {
            if (r == leave) continue;
            double factor = tab[r * LP_COLS + enter];
            if (factor > 1.0e-15 || factor < -1.0e-15) {
                for (int c = 0; c < LP_COLS; c++) {
                    tab[r * LP_COLS + c] -= factor * tab[leave * LP_COLS + c];
                }
            }
        }
        pivs++;
    }
    double obj = tab[LP_M * LP_COLS + LP_COLS - 1];
    double x = obj * 1000.0 + 0.5;
    *ok_out = ok;
    *pivs_out = pivs;
    *scaled_out = (x < 0.0) ? 0 : (int64_t)x;
}

void run_w4_simplex_lp(int64_t n) {
    int64_t solved = 0;
    int64_t pivots = 0;
    uint64_t h = 41;
    for (int64_t i = 0; i < n; i++) {
        int ok = 0;
        int64_t pivs = 0;
        int64_t sc = 0;
        solve_lp_one(i, &ok, &pivs, &sc);
        solved += ok;
        pivots += pivs;
        h = mix_hash(mix_hash(h, sc), pivs);
    }
    print_row("w4_simplex_lp", n, solved, pivots, h);
}
