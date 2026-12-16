/*
 * Deterministic multi-source priority event loop with bounded queues,
 * high/low water-mark backpressure, and two communicating stage loops
 * (`event_loop_pipeline`) — clean, idiomatic modular C11 baseline.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_EVENTS = 65536,
    MIN_EVENTS = 16,
    MAX_EVENTS = 10000000,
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
    LCG_SEED = 777,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647
};

static const uint64_t MASK56 = UINT64_C(72057594037927935);

typedef struct {
    int32_t data[Q_CAP];
    int head;
    int tail;
    int len;
} RingQueue;

typedef struct {
    int32_t val[CHAN_CAP];
    int32_t prio[CHAN_CAP];
    int head;
    int tail;
    int len;
} BoundedChan;

typedef struct {
    int processed;
    int dropped;
    int pauses;
    int resumes;
    uint64_t chk;
} LoopStats;

static int parse_events(const char *arg, int fallback) {
    if (!arg || !*arg) {
        return fallback;
    }
    char *end = NULL;
    long v = strtol(arg, &end, 10);
    if (end == arg) {
        return fallback;
    }
    if (v < MIN_EVENTS) {
        return MIN_EVENTS;
    }
    if (v > MAX_EVENTS) {
        return MAX_EVENTS;
    }
    return (int)v;
}

static int rq_push(RingQueue *q, int32_t v) {
    if (q->len >= Q_CAP) {
        return 0;
    }
    q->data[q->tail] = v;
    q->tail = (q->tail + 1) % Q_CAP;
    q->len++;
    return 1;
}

static int rq_pop(RingQueue *q, int32_t *out) {
    if (q->len <= 0) {
        return 0;
    }
    *out = q->data[q->head];
    q->head = (q->head + 1) % Q_CAP;
    q->len--;
    return 1;
}

static int chan_push(BoundedChan *c, int32_t val, int32_t prio) {
    if (c->len >= CHAN_CAP) {
        return 0;
    }
    c->val[c->tail] = val;
    c->prio[c->tail] = prio;
    c->tail = (c->tail + 1) % CHAN_CAP;
    c->len++;
    return 1;
}

static int chan_pop(BoundedChan *c, int32_t *val, int32_t *prio) {
    if (c->len <= 0) {
        return 0;
    }
    *val = c->val[c->head];
    *prio = c->prio[c->head];
    c->head = (c->head + 1) % CHAN_CAP;
    c->len--;
    return 1;
}

static int stage1_pop_highest(RingQueue queues[NUM_PRIOS], int32_t *out_payload, int32_t *out_prio) {
    for (int p = 0; p < NUM_PRIOS; p++) {
        if (rq_pop(&queues[p], out_payload)) {
            *out_prio = p;
            return 1;
        }
    }
    return 0;
}

static LoopStats run_event_loop(int total_events) {
    RingQueue queues[NUM_PRIOS] = {{{0}, 0, 0, 0}, {{0}, 0, 0, 0}, {{0}, 0, 0, 0}};
    BoundedChan chan = {{0}, {0}, 0, 0, 0};
    LoopStats st = {0, 0, 0, 0, 0};

    uint64_t rng = LCG_SEED;
    int ingested = 0;
    int paused = 0;
    int tick = 0;

    while (ingested < total_events || queues[PRIO_HI].len > 0 ||
           queues[PRIO_MID].len > 0 || queues[PRIO_LO].len > 0 || chan.len > 0) {
        /* 1. Multi-source ingress (gated by backpressure pause flag). */
        if (!paused) {
            for (int k = 0; k < INGRESS_BURST && ingested < total_events; k++) {
                rng = (rng * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
                int prio = (int)((rng >> PRIO_SHIFT) % NUM_PRIOS);
                int32_t payload = (int32_t)((rng >> PAYLOAD_SHIFT) & PAYLOAD_MASK);
                if (!rq_push(&queues[prio], payload)) {
                    st.dropped++;
                }
                ingested++;
            }
        }

        /* 2. Stage 1: priority drain into typed bounded channel. */
        for (int k = 0; k < STAGE1_BATCH && chan.len < CHAN_CAP; k++) {
            int32_t payload = 0;
            int32_t prio = 0;
            if (!stage1_pop_highest(queues, &payload, &prio)) {
                break;
            }
            int32_t transformed = (int32_t)((payload * (prio + PRIO_MULT_BASE) + tick) & VAL_MASK);
            (void)chan_push(&chan, transformed, prio);
        }

        /* High water-mark backpressure trigger. */
        if (!paused && chan.len >= CHAN_HI_WM) {
            paused = 1;
            st.pauses++;
        }

        /* 3. Stage 2: consumer drain from bounded channel. */
        int drain_limit = paused ? STAGE2_PAUSED : STAGE2_NORMAL;
        for (int k = 0; k < drain_limit; k++) {
            int32_t val = 0;
            int32_t prio = 0;
            if (!chan_pop(&chan, &val, &prio)) {
                break;
            }
            st.processed++;
            st.chk = (st.chk * (uint64_t)CHK_MULT
                      + (uint64_t)val
                      + (uint64_t)prio * (uint64_t)PRIO_CHK_WEIGHT)
                     & MASK56;
        }

        /* Low water-mark backpressure release. */
        if (paused && chan.len <= CHAN_LO_WM) {
            paused = 0;
            st.resumes++;
        }

        tick++;
    }

    return st;
}

int main(int argc, char **argv) {
    int total_events = (argc >= 2) ? parse_events(argv[1], DEFAULT_EVENTS) : DEFAULT_EVENTS;
    LoopStats st = run_event_loop(total_events);
    printf("events=%d processed=%d dropped=%d pauses=%d resumes=%d chk=%014llx\n",
           total_events, st.processed, st.dropped, st.pauses, st.resumes,
           (unsigned long long)st.chk);
    return 0;
}
