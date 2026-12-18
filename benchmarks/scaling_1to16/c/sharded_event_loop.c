/*
 * sharded_event_loop (C11 pthreads baseline) — 16 independent priority event-loop shards.
 * Matches benchmarks/scaling_1to16/zed/sharded_event_loop.zed bit-for-bit.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_EVENTS = 16384,
    TEST_EVENTS = 256,
    MIN_EVENTS = 16,
    MAX_EVENTS = 2000000,
    NUM_SHARDS = 16,
    Q_CAP = 64,
    CHAN_CAP = 32,
    CHAN_HI_WM = 24,
    CHAN_LO_WM = 8,
    INGRESS_BURST = 2,
    STAGE1_BATCH = 2,
    STAGE2_NORMAL = 1,
    STAGE2_PAUSED = 2,
    NUM_PRIOS = 3,
    PRIO_HI = 0,
    PRIO_MID = 1,
    PRIO_LO = 2,
    PRIO_SHIFT = 16,
    PAYLOAD_SHIFT = 8,
    PAYLOAD_MASK = 1023,
    VAL_MASK = 65535,
    PRIO_MULT_BASE = 3,
    CHK_MULT = 31,
    PRIO_CHK_WEIGHT = 17,
    LCG_SEED_BASE = 777,
    SHARD_SEED_STRIDE = 4099,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647
};

static const uint64_t MASK56 = 72057594037927935ULL;

typedef struct {
    int64_t data[Q_CAP];
    int head, tail, len;
} RingQueue;

typedef struct {
    int64_t vals[CHAN_CAP];
    int64_t prios[CHAN_CAP];
    int head, tail, len;
} BoundedChan;

typedef struct {
    int64_t proc;
    int64_t drop;
    int64_t pauses;
    int64_t resumes;
    uint64_t chk;
} ShardOut;

typedef struct {
    int shard_lo;
    int shard_hi;
    int64_t events_per_shard;
    ShardOut *outs;
} WorkerArg;

static int64_t parse_clamped(const char *s, int64_t fallback) {
    if (!s || !*s) return fallback;
    char *end = NULL;
    long long v = strtoll(s, &end, 10);
    if (end == s) return fallback;
    if (v < MIN_EVENTS) return MIN_EVENTS;
    if (v > MAX_EVENTS) return MAX_EVENTS;
    return (int64_t)v;
}

static int rq_push(RingQueue *q, int64_t v) {
    if (q->len >= Q_CAP) return 0;
    q->data[q->tail] = v;
    q->tail = (q->tail + 1) % Q_CAP;
    q->len++;
    return 1;
}

static int rq_pop(RingQueue *q, int64_t *out) {
    if (q->len <= 0) return 0;
    *out = q->data[q->head];
    q->head = (q->head + 1) % Q_CAP;
    q->len--;
    return 1;
}

static void chan_push(BoundedChan *c, int64_t val, int64_t prio) {
    if (c->len >= CHAN_CAP) return;
    c->vals[c->tail] = val;
    c->prios[c->tail] = prio;
    c->tail = (c->tail + 1) % CHAN_CAP;
    c->len++;
}

static int chan_pop(BoundedChan *c, int64_t *val, int64_t *prio) {
    if (c->len <= 0) return 0;
    *val = c->vals[c->head];
    *prio = c->prios[c->head];
    c->head = (c->head + 1) % CHAN_CAP;
    c->len--;
    return 1;
}

static ShardOut run_shard(int shard_id, int64_t total_events) {
    RingQueue q_hi = {{0}, 0, 0, 0};
    RingQueue q_mid = {{0}, 0, 0, 0};
    RingQueue q_lo = {{0}, 0, 0, 0};
    BoundedChan ch = {{0}, {0}, 0, 0, 0};
    int64_t rng = (LCG_SEED_BASE + (int64_t)shard_id * SHARD_SEED_STRIDE) & LCG_MASK;
    int64_t ing = 0, proc = 0, drop = 0, pauses = 0, resumes = 0, tick = 0;
    int paused = 0;
    uint64_t chk = 0;

    while (ing < total_events || q_hi.len > 0 || q_mid.len > 0 || q_lo.len > 0 || ch.len > 0) {
        for (int k = 0; !paused && k < INGRESS_BURST && ing < total_events; k++) {
            int64_t s = (rng * LCG_MULT + LCG_INC) & LCG_MASK;
            int64_t prio = (s >> PRIO_SHIFT) % NUM_PRIOS;
            int64_t payload = (s >> PAYLOAD_SHIFT) & PAYLOAD_MASK;
            int ok = 0;
            if (prio == PRIO_HI) ok = rq_push(&q_hi, payload);
            else if (prio == PRIO_MID) ok = rq_push(&q_mid, payload);
            else ok = rq_push(&q_lo, payload);
            if (!ok) drop++;
            rng = s;
            ing++;
        }

        for (int k = 0; k < STAGE1_BATCH && ch.len < CHAN_CAP; k++) {
            int64_t payload = 0;
            if (rq_pop(&q_hi, &payload)) {
                int64_t val = (payload * (PRIO_HI + PRIO_MULT_BASE) + tick) & VAL_MASK;
                chan_push(&ch, val, PRIO_HI);
            } else if (rq_pop(&q_mid, &payload)) {
                int64_t val = (payload * (PRIO_MID + PRIO_MULT_BASE) + tick) & VAL_MASK;
                chan_push(&ch, val, PRIO_MID);
            } else if (rq_pop(&q_lo, &payload)) {
                int64_t val = (payload * (PRIO_LO + PRIO_MULT_BASE) + tick) & VAL_MASK;
                chan_push(&ch, val, PRIO_LO);
            } else {
                break;
            }
        }

        if (!paused && ch.len >= CHAN_HI_WM) {
            paused = 1;
            pauses++;
        }

        int drain_limit = paused ? STAGE2_PAUSED : STAGE2_NORMAL;
        for (int k = 0; k < drain_limit; k++) {
            int64_t val = 0, prio = 0;
            if (!chan_pop(&ch, &val, &prio)) break;
            proc++;
            chk = (chk * CHK_MULT + (uint64_t)val + (uint64_t)(prio * PRIO_CHK_WEIGHT)) & MASK56;
        }

        if (paused && ch.len <= CHAN_LO_WM) {
            paused = 0;
            resumes++;
        }
        tick++;
    }

    ShardOut out = {proc, drop, pauses, resumes, chk};
    return out;
}

static void *worker_fn(void *arg) {
    WorkerArg *wa = (WorkerArg *)arg;
    for (int s = wa->shard_lo; s < wa->shard_hi; s++) {
        wa->outs[s] = run_shard(s, wa->events_per_shard);
    }
    return NULL;
}

static int resolve_threads(void) {
    const char *env = getenv("C_THREADS");
    if (!env || !*env) env = getenv("OMP_NUM_THREADS");
    if (!env || !*env) env = getenv("ZED_THREADS");
    int t = (env && *env) ? atoi(env) : 1;
    if (t < 1) t = 1;
    if (t > NUM_SHARDS) t = NUM_SHARDS;
    return t;
}

int main(int argc, char **argv) {
    int64_t events_per_shard = DEFAULT_EVENTS;
    if (argc >= 2) {
        events_per_shard = (strcmp(argv[1], "--test") == 0)
                               ? TEST_EVENTS
                               : parse_clamped(argv[1], DEFAULT_EVENTS);
    }

    int nthreads = resolve_threads();
    ShardOut outs[NUM_SHARDS];
    pthread_t tids[NUM_SHARDS];
    WorkerArg args[NUM_SHARDS];

    int base = NUM_SHARDS / nthreads;
    int rem = NUM_SHARDS % nthreads;
    int cur = 0;
    for (int t = 0; t < nthreads; t++) {
        int cnt = base + (t < rem ? 1 : 0);
        args[t].shard_lo = cur;
        args[t].shard_hi = cur + cnt;
        args[t].events_per_shard = events_per_shard;
        args[t].outs = outs;
        cur += cnt;
    }

    if (nthreads == 1) {
        worker_fn(&args[0]);
    } else {
        for (int t = 0; t < nthreads; t++) {
            pthread_create(&tids[t], NULL, worker_fn, &args[t]);
        }
        for (int t = 0; t < nthreads; t++) {
            pthread_join(tids[t], NULL);
        }
    }

    int64_t proc = 0, drop = 0, pauses = 0, resumes = 0;
    uint64_t chk = 0;
    for (int s = 0; s < NUM_SHARDS; s++) {
        proc += outs[s].proc;
        drop += outs[s].drop;
        pauses += outs[s].pauses;
        resumes += outs[s].resumes;
        chk = (chk + outs[s].chk) & MASK56;
    }

    printf("shards=%d events_per_shard=%lld processed=%lld dropped=%lld pauses=%lld resumes=%lld chk=%014llx\n",
           NUM_SHARDS, (long long)events_per_shard, (long long)proc, (long long)drop,
           (long long)pauses, (long long)resumes, (unsigned long long)chk);
    return 0;
}
