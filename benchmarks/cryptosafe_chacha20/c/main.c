/*
 * cryptosafe_chacha20 - RFC 8439 ChaCha20 20-round block mixing benchmark.
 *
 * Idiomatic modular C baseline (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11`):
 * implements RFC 8439 §2.3 quarter-round and 20-round block function cleanly without
 * hand-written SIMD intrinsics.
 *
 * Workload (parameter N, default 200000, clamped to 1..=5000000):
 *   Mixes N 64-byte ChaCha20 blocks (RFC 8439 §2.3.2 key/nonce, counter = 1..=N),
 *   folding all 16*N 32-bit keystream words into a deterministic 56-bit checksum.
 *
 * Output:
 *   blocks=<N> w0=<8-hex> w1=<8-hex> chk=<14-hex>\n
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MIN_N INT64_C(1)
#define MAX_N INT64_C(5000000)
#define DEFAULT_N INT64_C(200000)
#define MASK56 UINT64_C(0x00FFFFFFFFFFFFFF)
#define DOUBLE_ROUNDS 10

static inline uint32_t rotl32(uint32_t v, unsigned int r) {
    return (v << r) | (v >> (32U - r));
}

static inline void quarter_round(uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d) {
    *a += *b;
    *d = rotl32(*d ^ *a, 16U);
    *c += *d;
    *b = rotl32(*b ^ *c, 12U);
    *a += *b;
    *d = rotl32(*d ^ *a, 8U);
    *c += *d;
    *b = rotl32(*b ^ *c, 7U);
}

static void chacha20_block(uint32_t out[16], const uint32_t key[8], const uint32_t nonce[3], uint32_t counter) {
    uint32_t st[16] = {
        0x61707865U, 0x3320646eU, 0x79622d32U, 0x6b206574U,
        key[0], key[1], key[2], key[3],
        key[4], key[5], key[6], key[7],
        counter, nonce[0], nonce[1], nonce[2],
    };
    uint32_t x[16];
    for (int i = 0; i < 16; ++i) {
        x[i] = st[i];
    }
    for (int r = 0; r < DOUBLE_ROUNDS; ++r) {
        quarter_round(&x[0], &x[4], &x[8], &x[12]);
        quarter_round(&x[1], &x[5], &x[9], &x[13]);
        quarter_round(&x[2], &x[6], &x[10], &x[14]);
        quarter_round(&x[3], &x[7], &x[11], &x[15]);
        quarter_round(&x[0], &x[5], &x[10], &x[15]);
        quarter_round(&x[1], &x[6], &x[11], &x[12]);
        quarter_round(&x[2], &x[7], &x[8], &x[13]);
        quarter_round(&x[3], &x[4], &x[9], &x[14]);
    }
    for (int i = 0; i < 16; ++i) {
        out[i] = x[i] + st[i];
    }
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : (long)DEFAULT_N;
    if (raw < (long)MIN_N) {
        raw = (long)MIN_N;
    }
    if (raw > (long)MAX_N) {
        raw = (long)MAX_N;
    }
    const int64_t n = (int64_t)raw;

    const uint32_t key[8] = {
        0x03020100U, 0x07060504U, 0x0b0a0908U, 0x0f0e0d0cU,
        0x13121110U, 0x17161514U, 0x1b1a1918U, 0x1f1e1d1cU,
    };
    const uint32_t nonce[3] = {0x09000000U, 0x4a000000U, 0x00000000U};

    uint64_t chk = 0;
    uint32_t last_w0 = 0;
    uint32_t last_w1 = 0;
    uint32_t block[16];

    for (int64_t blk = 0; blk < n; ++blk) {
        chacha20_block(block, key, nonce, (uint32_t)(blk + 1));
        for (int i = 0; i < 16; ++i) {
            chk = (chk * UINT64_C(31) + (uint64_t)block[i]) & MASK56;
        }
        last_w0 = block[0];
        last_w1 = block[1];
    }

    printf("blocks=%" PRId64 " w0=%08" PRIx32 " w1=%08" PRIx32 " chk=%014" PRIx64 "\n",
           n, last_w0, last_w1, chk);
    return 0;
}
