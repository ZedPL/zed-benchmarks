#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_V = 4096,
    MIN_V = 3,
    MAX_V = 4000000,
    OUT_DEGREE = 4,
    LCG_SEED = 42,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    GLOBAL_JUMP_MASK = 7,
    LOCAL_WINDOW = 33,
    LOCAL_HALF = 16,
    UNVISITED = -1,
};

static const uint64_t MASK56 = 0x00FFFFFFFFFFFFFFULL;
static const uint64_t CHK_NODE_MUL = 31ULL;
static const uint64_t CHK_SCC_MUL = 131ULL;

static int parse_v(int argc, char **argv) {
    if (argc < 2) {
        return DEFAULT_V;
    }
    long raw = strtol(argv[1], NULL, 10);
    if (raw < MIN_V) {
        return MIN_V;
    }
    if (raw > MAX_V) {
        return MAX_V;
    }
    return (int)raw;
}

static void build_csr_graph(int v, int *edges) {
    uint64_t state = (uint64_t)LCG_SEED;
    for (int u = 0; u < v; u++) {
        for (int k = 0; k < OUT_DEGREE; k++) {
            state = (state * (uint64_t)LCG_MUL + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
            int r = (int)state;
            int dst;
            if ((r & GLOBAL_JUMP_MASK) == 0) {
                dst = (r >> 3) % v;
            } else {
                int off = ((r >> 3) % LOCAL_WINDOW) - LOCAL_HALF;
                dst = (u + off) % v;
                if (dst < 0) {
                    dst += v;
                }
            }
            if (dst == u) {
                dst = (u + 1) % v;
            }
            edges[u * OUT_DEGREE + k] = dst;
        }
    }
}

typedef struct {
    int sccs;
    int max_scc;
    uint64_t chk;
} TarjanResult;

static TarjanResult run_tarjan_scc(int v, const int *edges) {
    int *disc = (int *)malloc((size_t)v * sizeof(int));
    int *low = (int *)malloc((size_t)v * sizeof(int));
    uint8_t *on_stack = (uint8_t *)calloc((size_t)v, sizeof(uint8_t));
    int *t_stack = (int *)malloc((size_t)v * sizeof(int));
    int *call_v = (int *)malloc((size_t)v * sizeof(int));
    int *call_e = (int *)malloc((size_t)v * sizeof(int));
    if (!disc || !low || !on_stack || !t_stack || !call_v || !call_e) {
        free(disc);
        free(low);
        free(on_stack);
        free(t_stack);
        free(call_v);
        free(call_e);
        exit(1);
    }

    for (int i = 0; i < v; i++) {
        disc[i] = UNVISITED;
        low[i] = 0;
    }

    int timer = 0;
    int t_len = 0;
    int c_len = 0;
    int sccs = 0;
    int max_scc = 0;
    uint64_t chk = 0;

    for (int root = 0; root < v; root++) {
        if (disc[root] != UNVISITED) {
            continue;
        }
        disc[root] = timer;
        low[root] = timer;
        timer++;
        t_stack[t_len++] = root;
        on_stack[root] = 1;
        call_v[c_len] = root;
        call_e[c_len] = 0;
        c_len++;

        while (c_len > 0) {
            int top = c_len - 1;
            int u = call_v[top];
            int ei = call_e[top];
            if (ei < OUT_DEGREE) {
                call_e[top] = ei + 1;
                int w = edges[u * OUT_DEGREE + ei];
                if (disc[w] == UNVISITED) {
                    disc[w] = timer;
                    low[w] = timer;
                    timer++;
                    t_stack[t_len++] = w;
                    on_stack[w] = 1;
                    call_v[c_len] = w;
                    call_e[c_len] = 0;
                    c_len++;
                } else if (on_stack[w] != 0) {
                    if (disc[w] < low[u]) {
                        low[u] = disc[w];
                    }
                }
            } else {
                c_len--;
                if (low[u] == disc[u]) {
                    int comp_size = 0;
                    for (;;) {
                        t_len--;
                        int member = t_stack[t_len];
                        on_stack[member] = 0;
                        comp_size++;
                        chk = (chk * CHK_NODE_MUL + (uint64_t)(member + 1)) & MASK56;
                        if (member == u) {
                            break;
                        }
                    }
                    sccs++;
                    if (comp_size > max_scc) {
                        max_scc = comp_size;
                    }
                    chk = (chk * CHK_SCC_MUL + (uint64_t)comp_size) & MASK56;
                }
                if (c_len > 0) {
                    int parent = call_v[c_len - 1];
                    if (low[u] < low[parent]) {
                        low[parent] = low[u];
                    }
                }
            }
        }
    }

    free(disc);
    free(low);
    free(on_stack);
    free(t_stack);
    free(call_v);
    free(call_e);

    TarjanResult res = {sccs, max_scc, chk};
    return res;
}

int main(int argc, char **argv) {
    int v = parse_v(argc, argv);
    int *edges = (int *)malloc((size_t)v * (size_t)OUT_DEGREE * sizeof(int));
    if (!edges) {
        return 1;
    }

    build_csr_graph(v, edges);
    TarjanResult res = run_tarjan_scc(v, edges);
    printf("vertices=%d edges=%d sccs=%d max_scc=%d chk=%014llx\n",
           v,
           v * OUT_DEGREE,
           res.sccs,
           res.max_scc,
           (unsigned long long)res.chk);

    free(edges);
    return 0;
}
