/* C11 (-O3 -march=native) reference for W1 (CDCL SAT) and W2 (Bit-Parallel N-Queens). */
#include "solver_common.h"

#define SAT_NVARS 10
#define SAT_NCLAUSES 24
#define SAT_MAX_CLAUSES 64

typedef struct {
    int vals[SAT_NVARS];
    int levels[SAT_NVARS];
    int trail[SAT_NVARS];
    int dec_var[SAT_NVARS + 1];
    int dec_pol[SAT_NVARS + 1];
    int dec_pos[SAT_NVARS + 1];
    int ncls;
    int tlen;
    int lvl;
    int64_t ops;
} SatState;

static inline int mk_lit(int v, int neg) { return v * 2 + neg; }

static inline int eval_lit(const int *vals, int lit) {
    int v = vals[lit >> 1];
    return (lit & 1) ? -v : v;
}

static void gen_formula(int64_t inst, int cls[SAT_MAX_CLAUSES * 3]) {
    int64_t s = (INT64_C(42424242) + inst * INT64_C(1000003)) & LCG_MASK;
    int fam = (int)(inst % 3);
    for (int c = 0; c < SAT_NCLAUSES; c++) {
        int64_t s1 = lcg_next(s);
        int64_t s2 = lcg_next(s1);
        int64_t s3 = lcg_next(s2);
        int v0 = (int)((s1 / 16) % SAT_NVARS);
        int v1 = (v0 + 1 + (int)((s2 / 16) % (SAT_NVARS - 1))) % SAT_NVARS;
        int v2 = (v1 + 1 + (int)((s3 / 16) % (SAT_NVARS - 2))) % SAT_NVARS;
        int l0, l1, l2;
        if (fam == 0) {
            l0 = mk_lit(v0, v0 & 1);
            l1 = mk_lit(v1, (int)((s2 / 8) & 1));
            l2 = mk_lit(v2, (int)((s3 / 8) & 1));
        } else if (fam == 1 && c < 5) {
            if (c == 0) {
                l0 = mk_lit(0, 0);
                l1 = mk_lit(0, 0);
            } else if (c == 4) {
                l0 = mk_lit(3, 1);
                l1 = mk_lit(3, 1);
            } else {
                l0 = mk_lit(c - 1, 1);
                l1 = mk_lit(c, 0);
            }
            l2 = l1;
        } else {
            l0 = mk_lit(v0, (int)((s1 / 8) & 1));
            l1 = mk_lit(v1, (int)((s2 / 8) & 1));
            l2 = mk_lit(v2, (int)((s3 / 8) & 1));
        }
        cls[c * 3 + 0] = l0;
        cls[c * 3 + 1] = l1;
        cls[c * 3 + 2] = l2;
        s = s3;
    }
}

static int sat_propagate(const int *cls, SatState *st, int64_t *props_out) {
    int64_t props = 0;
    int changed = 1;
    while (changed) {
        changed = 0;
        for (int c = 0; c < st->ncls; c++) {
            int l0 = cls[c * 3 + 0];
            int l1 = cls[c * 3 + 1];
            int l2 = cls[c * 3 + 2];
            int e0 = eval_lit(st->vals, l0);
            int e1 = eval_lit(st->vals, l1);
            int e2 = eval_lit(st->vals, l2);
            if (e0 == 1 || e1 == 1 || e2 == 1) continue;
            int u = (e0 == 0) + (e1 == 0) + (e2 == 0);
            if (u == 0) {
                *props_out = props;
                return 1;
            }
            if (u == 1) {
                int ulit = (e0 == 0) ? l0 : ((e1 == 0) ? l1 : l2);
                int uvar = ulit >> 1;
                st->vals[uvar] = (ulit & 1) ? -1 : 1;
                st->levels[uvar] = st->lvl;
                st->trail[st->tlen++] = uvar;
                props++;
                changed = 1;
            }
        }
    }
    *props_out = props;
    return 0;
}

static int sat_handle_conflict(int *cls, SatState *st) {
    if (st->lvl == 0) {
        st->ops++;
        return 0;
    }
    int ub = st->lvl;
    while (ub > 0 && st->dec_pol[ub] == 1) ub--;
    if (ub == 0) {
        st->ops++;
        return 0;
    }
    int cut = st->dec_pos[ub];
    int dv = st->dec_var[ub];
    while (st->tlen > cut) {
        int x = st->trail[--st->tlen];
        st->vals[x] = 0;
        st->levels[x] = 0;
    }
    if (st->ncls < SAT_MAX_CLAUSES && ub >= 2) {
        int dv_prev = st->dec_var[ub - 1];
        cls[st->ncls * 3 + 0] = mk_lit(dv, 1);
        cls[st->ncls * 3 + 1] = mk_lit(dv_prev, 1);
        cls[st->ncls * 3 + 2] = mk_lit(dv_prev, 1);
        st->ncls++;
    }
    st->vals[dv] = -1;
    st->levels[dv] = ub;
    st->trail[cut] = dv;
    st->dec_pol[ub] = 1;
    st->tlen = cut + 1;
    st->lvl = ub;
    st->ops++;
    return 1;
}

static void solve_sat_instance(int cls[SAT_MAX_CLAUSES * 3], int *sat_out,
                               int64_t *ops_out, int64_t *mh_out) {
    SatState st = {0};
    st.ncls = SAT_NCLAUSES;
    int sat = 0;
    for (;;) {
        int64_t props = 0;
        int conf = sat_propagate(cls, &st, &props);
        st.ops += props;
        if (conf) {
            if (!sat_handle_conflict(cls, &st)) {
                sat = 0;
                break;
            }
        } else {
            int nxt = -1;
            for (int i = 0; i < SAT_NVARS; i++) {
                if (st.vals[i] == 0) {
                    nxt = i;
                    break;
                }
            }
            if (nxt < 0) {
                sat = 1;
                break;
            }
            st.lvl++;
            st.dec_var[st.lvl] = nxt;
            st.dec_pol[st.lvl] = 0;
            st.dec_pos[st.lvl] = st.tlen;
            st.vals[nxt] = 1;
            st.levels[nxt] = st.lvl;
            st.trail[st.tlen++] = nxt;
            st.ops++;
        }
    }
    int64_t mh = 0;
    if (sat) {
        for (int i = 0; i < SAT_NVARS; i++) {
            mh = mh * 2 + (st.vals[i] == 1 ? 1 : 0);
        }
    }
    *sat_out = sat;
    *ops_out = st.ops;
    *mh_out = mh;
}

void run_w1_cdcl_sat(int64_t n) {
    int64_t sat_total = 0;
    int64_t ops_total = 0;
    uint64_t h = 17;
    int cls[SAT_MAX_CLAUSES * 3];
    for (int64_t i = 0; i < n; i++) {
        gen_formula(i, cls);
        int sat = 0;
        int64_t ops = 0;
        int64_t mh = 0;
        solve_sat_instance(cls, &sat, &ops, &mh);
        sat_total += sat;
        ops_total += ops;
        h = mix_hash(mix_hash(h, (int64_t)sat * 1024 + mh), ops);
    }
    print_row("w1_cdcl_sat", n, sat_total, ops_total, h);
}

#define NQ_BOARD_N 11
#define NQ_FULL_MASK 2047U

static uint64_t nq_dfs(uint32_t cols, uint32_t d1, uint32_t d2) {
    if (cols == NQ_FULL_MASK) return 65537ULL;
    uint32_t avail = NQ_FULL_MASK & ~(cols | d1 | d2);
    uint64_t acc = 65536ULL;
    while (avail != 0U) {
        uint32_t lsb = avail & (0U - avail);
        uint32_t nd1 = ((d1 | lsb) << 1) & NQ_FULL_MASK;
        uint32_t nd2 = (d2 | lsb) >> 1;
        acc += nq_dfs(cols | lsb, nd1, nd2);
        avail ^= lsb;
    }
    return acc;
}

void run_w2_nqueens(int64_t reps) {
    int64_t sols = 0;
    int64_t nodes = 0;
    uint64_t h = 23;
    for (int64_t i = 0; i < reps; i++) {
        uint64_t packed = nq_dfs(0U, 0U, 0U);
        int64_t s = (int64_t)(packed & 65535ULL);
        int64_t nd = (int64_t)(packed >> 16);
        sols += s;
        nodes += nd;
        h = mix_hash(mix_hash(h, s + NQ_BOARD_N), nd);
    }
    print_row("w2_nqueens", reps, sols, nodes, h);
}
