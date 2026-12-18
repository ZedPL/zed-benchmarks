/*
 * crypto_sha256_blake3 - SHA-256 (FIPS 180-4) & BLAKE3 streaming hash shootout.
 *
 * Idiomatic C11 reference (`gcc -std=c11 -O3 -march=native -ffp-contract=off
 * -Wall -Wextra -Werror`): implements full FIPS 180-4 SHA-256 and full BLAKE3
 * (1024-byte chunks, 64-byte blocks, Merkle CV stack, CHUNK_START/CHUNK_END/
 * PARENT/ROOT flags) without hand-written SIMD intrinsics.
 *
 * Verifies official NIST SHA-256 and BLAKE3 specification test vectors, then
 * hashes a deterministic N-byte buffer (`buf[i] = i % 251`, default N = 1 MB).
 *
 * Usage: crypto_sha256_blake3 [N] (default N = 1048576, clamped 0..=1048576)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 1048576,
    MAX_N = 1048576,
    BLOCK_LEN = 64,
    CHUNK_LEN = 1024,
    B3_CHUNK_START = 1,
    B3_CHUNK_END = 2,
    B3_PARENT = 4,
    B3_ROOT = 8
};

static const uint32_t SHA256_K[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
    0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
    0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
    0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
    0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
    0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
    0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

static const uint32_t B3_IV[8] = {
    0x6A09E667U, 0xBB67AE85U, 0x3C6EF372U, 0xA54FF53AU,
    0x510E527FU, 0x9B05688CU, 0x1F83D9ABU, 0x5BE0CD19U
};

static inline uint32_t rotr32(uint32_t x, unsigned int n) {
    return (x >> n) | (x << (32U - n));
}

static inline uint32_t load_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static inline uint32_t load_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void sha256_compress(uint32_t h[8], const uint8_t blk[BLOCK_LEN]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = load_be32(blk + (size_t)i * 4U);
    }
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = rotr32(w[i - 15], 7U) ^ rotr32(w[i - 15], 18U) ^ (w[i - 15] >> 3);
        const uint32_t s1 = rotr32(w[i - 2], 17U) ^ rotr32(w[i - 2], 19U) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
        const uint32_t S1 = rotr32(e, 6U) ^ rotr32(e, 11U) ^ rotr32(e, 25U);
        const uint32_t ch = g ^ (e & (f ^ g));
        const uint32_t t1 = hh + S1 + ch + SHA256_K[i] + w[i];
        const uint32_t S0 = rotr32(a, 2U) ^ rotr32(a, 13U) ^ rotr32(a, 22U);
        const uint32_t maj = (a & b) | (c & (a | b));
        const uint32_t t2 = S0 + maj;
        hh = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += hh;
}

static void sha256_hash(const uint8_t *data, size_t len, uint32_t out[8]) {
    out[0] = 0x6a09e667U;
    out[1] = 0xbb67ae85U;
    out[2] = 0x3c6ef372U;
    out[3] = 0xa54ff53aU;
    out[4] = 0x510e527fU;
    out[5] = 0x9b05688cU;
    out[6] = 0x1f83d9abU;
    out[7] = 0x5be0cd19U;

    size_t pos = 0;
    while (pos + BLOCK_LEN <= len) {
        sha256_compress(out, data + pos);
        pos += BLOCK_LEN;
    }
    uint8_t tail[BLOCK_LEN];
    const size_t rem = len - pos;
    memset(tail, 0, sizeof(tail));
    if (rem > 0) {
        memcpy(tail, data + pos, rem);
    }
    tail[rem] = 0x80U;
    if (rem >= 56U) {
        sha256_compress(out, tail);
        memset(tail, 0, sizeof(tail));
    }
    const uint64_t bit_len = (uint64_t)len * UINT64_C(8);
    for (int i = 0; i < 8; ++i) {
        tail[56 + i] = (uint8_t)((bit_len >> (56 - i * 8)) & 0xFFU);
    }
    sha256_compress(out, tail);
}

static inline void b3_g(uint32_t s[16], int a, int b, int c, int d, uint32_t mx, uint32_t my) {
    s[a] = s[a] + s[b] + mx;
    s[d] = rotr32(s[d] ^ s[a], 16U);
    s[c] = s[c] + s[d];
    s[b] = rotr32(s[b] ^ s[c], 12U);
    s[a] = s[a] + s[b] + my;
    s[d] = rotr32(s[d] ^ s[a], 8U);
    s[c] = s[c] + s[d];
    s[b] = rotr32(s[b] ^ s[c], 7U);
}

static void b3_compress(const uint32_t cv[8], const uint32_t m_in[16], uint64_t counter,
                        uint32_t block_len, uint32_t flags, uint32_t out[8]) {
    uint32_t s[16] = {
        cv[0], cv[1], cv[2], cv[3], cv[4], cv[5], cv[6], cv[7],
        B3_IV[0], B3_IV[1], B3_IV[2], B3_IV[3],
        (uint32_t)(counter & 0xFFFFFFFFU), (uint32_t)(counter >> 32),
        block_len, flags
    };
    uint32_t m[16];
    memcpy(m, m_in, sizeof(m));
    for (int r = 0; r < 7; ++r) {
        b3_g(s, 0, 4, 8, 12, m[0], m[1]);
        b3_g(s, 1, 5, 9, 13, m[2], m[3]);
        b3_g(s, 2, 6, 10, 14, m[4], m[5]);
        b3_g(s, 3, 7, 11, 15, m[6], m[7]);
        b3_g(s, 0, 5, 10, 15, m[8], m[9]);
        b3_g(s, 1, 6, 11, 12, m[10], m[11]);
        b3_g(s, 2, 7, 8, 13, m[12], m[13]);
        b3_g(s, 3, 4, 9, 14, m[14], m[15]);
        if (r < 6) {
            uint32_t p[16] = {
                m[2], m[6], m[3], m[10], m[7], m[0], m[4], m[13],
                m[1], m[11], m[12], m[5], m[9], m[14], m[15], m[8]
            };
            memcpy(m, p, sizeof(m));
        }
    }
    for (int i = 0; i < 8; ++i) {
        out[i] = s[i] ^ s[i + 8];
    }
}

static void b3_chunk_cv(const uint8_t *chunk, size_t len, uint64_t chunk_counter,
                        uint32_t root_flag, uint32_t out_cv[8]) {
    uint32_t cv[8];
    memcpy(cv, B3_IV, sizeof(cv));
    size_t pos = 0;
    uint32_t blk_idx = 0;
    for (;;) {
        const size_t rem = len - pos;
        const size_t take = (rem > BLOCK_LEN) ? (size_t)BLOCK_LEN : rem;
        uint8_t blk[BLOCK_LEN];
        memset(blk, 0, sizeof(blk));
        if (take > 0) {
            memcpy(blk, chunk + pos, take);
        }
        uint32_t m[16];
        for (int i = 0; i < 16; ++i) {
            m[i] = load_le32(blk + (size_t)i * 4U);
        }
        uint32_t flags = (blk_idx == 0) ? (uint32_t)B3_CHUNK_START : 0U;
        if (pos + take == len) {
            flags |= (uint32_t)B3_CHUNK_END | root_flag;
            b3_compress(cv, m, chunk_counter, (uint32_t)take, flags, out_cv);
            return;
        }
        uint32_t next_cv[8];
        b3_compress(cv, m, chunk_counter, (uint32_t)BLOCK_LEN, flags, next_cv);
        memcpy(cv, next_cv, sizeof(cv));
        pos += BLOCK_LEN;
        blk_idx++;
    }
}

static void b3_parent_cv(const uint32_t left[8], const uint32_t right[8],
                         uint32_t root_flag, uint32_t out[8]) {
    uint32_t m[16];
    memcpy(m, left, 8U * sizeof(uint32_t));
    memcpy(m + 8, right, 8U * sizeof(uint32_t));
    b3_compress(B3_IV, m, 0ULL, (uint32_t)BLOCK_LEN, (uint32_t)B3_PARENT | root_flag, out);
}

static void b3_hash(const uint8_t *data, size_t len, uint32_t out[8]) {
    if (len <= CHUNK_LEN) {
        b3_chunk_cv(data, len, 0ULL, (uint32_t)B3_ROOT, out);
        return;
    }
    uint32_t stack[54][8];
    size_t sp = 0;
    uint64_t chunk_counter = 0;
    size_t pos = 0;
    while (pos < len) {
        const size_t take = (len - pos > CHUNK_LEN) ? (size_t)CHUNK_LEN : (len - pos);
        uint32_t cv[8];
        b3_chunk_cv(data + pos, take, chunk_counter, 0U, cv);
        chunk_counter++;
        pos += take;
        if (pos < len) {
            uint64_t total = chunk_counter;
            while ((total & 1ULL) == 0ULL) {
                uint32_t merged[8];
                b3_parent_cv(stack[--sp], cv, 0U, merged);
                memcpy(cv, merged, sizeof(cv));
                total >>= 1;
            }
            memcpy(stack[sp++], cv, sizeof(cv));
        } else {
            while (sp > 1) {
                uint32_t merged[8];
                b3_parent_cv(stack[--sp], cv, 0U, merged);
                memcpy(cv, merged, sizeof(cv));
            }
            b3_parent_cv(stack[--sp], cv, (uint32_t)B3_ROOT, out);
        }
    }
}

static void fmt_sha256_hex(const uint32_t h[8], char out[65]) {
    for (int i = 0; i < 8; ++i) {
        snprintf(out + (size_t)i * 8U, 9U, "%08" PRIx32, h[i]);
    }
    out[64] = '\0';
}

static void fmt_b3_hex(const uint32_t h[8], char out[65]) {
    for (int i = 0; i < 8; ++i) {
        const uint32_t w = h[i];
        snprintf(out + (size_t)i * 8U, 9U, "%02x%02x%02x%02x",
                 (unsigned)(w & 0xFFU), (unsigned)((w >> 8) & 0xFFU),
                 (unsigned)((w >> 16) & 0xFFU), (unsigned)((w >> 24) & 0xFFU));
    }
    out[64] = '\0';
}

static bool verify_vectors(void) {
    uint32_t h[8];
    char hex[65];

    sha256_hash((const uint8_t *)"", 0U, h);
    fmt_sha256_hex(h, hex);
    if (strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") != 0) {
        return false;
    }
    sha256_hash((const uint8_t *)"abc", 3U, h);
    fmt_sha256_hex(h, hex);
    if (strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != 0) {
        return false;
    }
    const char *v448 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha256_hash((const uint8_t *)v448, 56U, h);
    fmt_sha256_hex(h, hex);
    if (strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") != 0) {
        return false;
    }

    uint8_t seq[1025];
    for (size_t i = 0; i < sizeof(seq); ++i) {
        seq[i] = (uint8_t)(i % 251U);
    }
    b3_hash(seq, 0U, h);
    fmt_b3_hex(h, hex);
    if (strcmp(hex, "af1349b9f5f9a1a6a0404dea36dcc9499bcb25c9adc112b7cc9a93cae41f3262") != 0) {
        return false;
    }
    b3_hash(seq, 64U, h);
    fmt_b3_hex(h, hex);
    if (strcmp(hex, "4eed7141ea4a5cd4b788606bd23f46e212af9cacebacdc7d1f4c6dc7f2511b98") != 0) {
        return false;
    }
    b3_hash(seq, 1025U, h);
    fmt_b3_hex(h, hex);
    if (strcmp(hex, "d00278ae47eb27b34faecf67b4fe263f82d5412916c1ffd97c8cb7fb814b8444") != 0) {
        return false;
    }
    return true;
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : (long)DEFAULT_N;
    if (raw < 0) {
        raw = 0;
    }
    if (raw > (long)MAX_N) {
        raw = (long)MAX_N;
    }
    const size_t n = (size_t)raw;
    if (!verify_vectors()) {
        fprintf(stderr, "vector verification failed\n");
        return 1;
    }
    uint8_t *buf = (uint8_t *)malloc(n > 0 ? n : 1U);
    if (!buf) {
        return 1;
    }
    for (size_t i = 0; i < n; ++i) {
        buf[i] = (uint8_t)(i % 251U);
    }
    uint32_t sha_out[8];
    uint32_t b3_out[8];
    sha256_hash(buf, n, sha_out);
    b3_hash(buf, n, b3_out);
    free(buf);

    char sha_hex[65];
    char b3_hex[65];
    fmt_sha256_hex(sha_out, sha_hex);
    fmt_b3_hex(b3_out, b3_hex);
    printf("bytes=%zu vectors=ok sha256=%s blake3=%s\n", n, sha_hex, b3_hex);
    return 0;
}
