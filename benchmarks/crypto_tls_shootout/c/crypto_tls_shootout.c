/*
 * Idiomatic C11 (-O3 -march=native) reference for benchmarks/crypto_tls_shootout.
 * Exact bit-for-bit parity with pure-Zed @cryptosafe ChaCha20-Poly1305 (RFC 8439),
 * BLAKE3, and X25519 (RFC 7748).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rotl32(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static uint32_t rotr32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void print_hex32_le(uint32_t w) {
    printf("%02x%02x%02x%02x", w & 0xFFU, (w >> 8) & 0xFFU, (w >> 16) & 0xFFU, w >> 24);
}

static uint64_t parse_u64_arg(const char *s, uint64_t fallback) {
    if (!s || !*s) return fallback;
    char *end = NULL;
    unsigned long long v = strtoull(s, &end, 10);
    return (end == s) ? fallback : (uint64_t)((v > 1000000ULL) ? 1000000ULL : v);
}

/* --- Workload 1: RFC 8439 ChaCha20-Poly1305 AEAD --- */

static const uint32_t CC_C[4] = { 0x61707865U, 0x3320646EU, 0x79622D32U, 0x6B206574U };

static void cc_qr(uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d) {
    *a += *b; *d = rotl32(*d ^ *a, 16);
    *c += *d; *b = rotl32(*b ^ *c, 12);
    *a += *b; *d = rotl32(*d ^ *a, 8);
    *c += *d; *b = rotl32(*b ^ *c, 7);
}

static void cc_block(const uint32_t in[16], uint32_t out[16]) {
    uint32_t x[16];
    memcpy(x, in, sizeof(x));
    for (int i = 0; i < 10; ++i) {
        cc_qr(&x[0], &x[4], &x[8], &x[12]);
        cc_qr(&x[1], &x[5], &x[9], &x[13]);
        cc_qr(&x[2], &x[6], &x[10], &x[14]);
        cc_qr(&x[3], &x[7], &x[11], &x[15]);
        cc_qr(&x[0], &x[5], &x[10], &x[15]);
        cc_qr(&x[1], &x[6], &x[11], &x[12]);
        cc_qr(&x[2], &x[7], &x[8], &x[13]);
        cc_qr(&x[3], &x[4], &x[9], &x[14]);
    }
    for (int i = 0; i < 16; ++i) out[i] = x[i] + in[i];
}

typedef struct {
    uint64_t r[5], s[5];
    uint32_t pad[4];
} PolyKey;

static void poly_init(PolyKey *pk, const uint32_t b[16]) {
    uint32_t t0 = b[0] & 0x0FFFFFFFU;
    uint32_t t1 = b[1] & 0x0FFFFFFCU;
    uint32_t t2 = b[2] & 0x0FFFFFFCU;
    uint32_t t3 = b[3] & 0x0FFFFFFCU;
    pk->r[0] = t0 & 0x3FFFFFFU;
    pk->r[1] = ((t0 >> 26) | (t1 << 6)) & 0x3FFFFFFU;
    pk->r[2] = ((t1 >> 20) | (t2 << 12)) & 0x3FFFFFFU;
    pk->r[3] = ((t2 >> 14) | (t3 << 18)) & 0x3FFFFFFU;
    pk->r[4] = (t3 >> 8);
    for (int i = 1; i < 5; ++i) pk->s[i] = pk->r[i] * 5ULL;
    pk->s[0] = 0;
    for (int i = 0; i < 4; ++i) pk->pad[i] = b[4 + i];
}

static void poly_block(
    uint64_t h[5], const PolyKey *pk,
    uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3, uint64_t hibit
) {
    h[0] += w0 & 0x3FFFFFFU;
    h[1] += ((w0 >> 26) | ((uint64_t)w1 << 6)) & 0x3FFFFFFU;
    h[2] += ((w1 >> 20) | ((uint64_t)w2 << 12)) & 0x3FFFFFFU;
    h[3] += ((w2 >> 14) | ((uint64_t)w3 << 18)) & 0x3FFFFFFU;
    h[4] += (w3 >> 8) | hibit;
    uint64_t d0 = h[0]*pk->r[0] + h[1]*pk->s[4] + h[2]*pk->s[3] + h[3]*pk->s[2] + h[4]*pk->s[1];
    uint64_t d1 = h[0]*pk->r[1] + h[1]*pk->r[0] + h[2]*pk->s[4] + h[3]*pk->s[3] + h[4]*pk->s[2];
    uint64_t d2 = h[0]*pk->r[2] + h[1]*pk->r[1] + h[2]*pk->r[0] + h[3]*pk->s[4] + h[4]*pk->s[3];
    uint64_t d3 = h[0]*pk->r[3] + h[1]*pk->r[2] + h[2]*pk->r[1] + h[3]*pk->r[0] + h[4]*pk->s[4];
    uint64_t d4 = h[0]*pk->r[4] + h[1]*pk->r[3] + h[2]*pk->r[2] + h[3]*pk->r[1] + h[4]*pk->r[0];
    uint64_t c = d0 >> 26; h[0] = d0 & 0x3FFFFFFU;
    d1 += c; c = d1 >> 26; h[1] = d1 & 0x3FFFFFFU;
    d2 += c; c = d2 >> 26; h[2] = d2 & 0x3FFFFFFU;
    d3 += c; c = d3 >> 26; h[3] = d3 & 0x3FFFFFFU;
    d4 += c; c = d4 >> 26; h[4] = d4 & 0x3FFFFFFU;
    h[0] += c * 5ULL; c = h[0] >> 26; h[0] &= 0x3FFFFFFU;
    h[1] += c;
}

static void poly_finish(uint64_t h[5], const PolyKey *pk, uint32_t tag[4]) {
    uint64_t c = h[1] >> 26; h[1] &= 0x3FFFFFFU;
    h[2] += c; c = h[2] >> 26; h[2] &= 0x3FFFFFFU;
    h[3] += c; c = h[3] >> 26; h[3] &= 0x3FFFFFFU;
    h[4] += c; c = h[4] >> 26; h[4] &= 0x3FFFFFFU;
    h[0] += c * 5ULL; c = h[0] >> 26; h[0] &= 0x3FFFFFFU;
    h[1] += c;
    uint64_t g0 = h[0] + 5ULL; c = g0 >> 26; g0 &= 0x3FFFFFFU;
    uint64_t g1 = h[1] + c; c = g1 >> 26; g1 &= 0x3FFFFFFU;
    uint64_t g2 = h[2] + c; c = g2 >> 26; g2 &= 0x3FFFFFFU;
    uint64_t g3 = h[3] + c; c = g3 >> 26; g3 &= 0x3FFFFFFU;
    uint64_t g4 = h[4] + c - (1ULL << 26);
    uint64_t mask = (g4 >> 63) - 1ULL;
    uint64_t f0 = (g0 & mask) | (h[0] & ~mask);
    uint64_t f1 = (g1 & mask) | (h[1] & ~mask);
    uint64_t f2 = (g2 & mask) | (h[2] & ~mask);
    uint64_t f3 = (g3 & mask) | (h[3] & ~mask);
    uint64_t f4 = (g4 & mask) | (h[4] & ~mask);
    uint64_t t0 = ((f0 | (f1 << 26)) & 0xFFFFFFFFULL) + pk->pad[0];
    uint64_t t1 = (((f1 >> 6) | (f2 << 20)) & 0xFFFFFFFFULL) + pk->pad[1] + (t0 >> 32);
    uint64_t t2 = (((f2 >> 12) | (f3 << 14)) & 0xFFFFFFFFULL) + pk->pad[2] + (t1 >> 32);
    uint64_t t3 = (((f3 >> 18) | (f4 << 8)) & 0xFFFFFFFFULL) + pk->pad[3] + (t2 >> 32);
    tag[0] = (uint32_t)t0; tag[1] = (uint32_t)t1; tag[2] = (uint32_t)t2; tag[3] = (uint32_t)t3;
}

static int verify_rfc8439_vec(void) {
    uint32_t st[16] = {
        CC_C[0], CC_C[1], CC_C[2], CC_C[3],
        0x83828180U, 0x87868584U, 0x8B8A8988U, 0x8F8E8D8CU,
        0x93929190U, 0x97969594U, 0x9B9A9998U, 0x9F9E9D9CU,
        0U, 0x00000007U, 0x43424140U, 0x47464544U
    };
    static const uint32_t PT[32] = {
        0x6964614CU, 0x61207365U, 0x4720646EU, 0x6C746E65U,
        0x6E656D65U, 0x20666F20U, 0x20656874U, 0x73616C63U,
        0x666F2073U, 0x39392720U, 0x6649203AU, 0x63204920U,
        0x646C756FU, 0x66666F20U, 0x79207265U, 0x6F20756FU,
        0x20796C6EU, 0x20656E6FU, 0x20706974U, 0x20726F66U,
        0x20656874U, 0x75747566U, 0x202C6572U, 0x736E7573U,
        0x65657263U, 0x6F77206EU, 0x20646C75U, 0x69206562U,
        0x00002E74U, 0U, 0U, 0U
    };
    uint32_t blk0[16], ks1[16], ks2[16], tag[4];
    cc_block(st, blk0);
    st[12] = 1U; cc_block(st, ks1);
    st[12] = 2U; cc_block(st, ks2);
    PolyKey pk; poly_init(&pk, blk0);
    uint64_t h[5] = { 0, 0, 0, 0, 0 };
    const uint64_t hb = 1ULL << 24;
    poly_block(h, &pk, 0x53525150U, 0xC3C2C1C0U, 0xC7C6C5C4U, 0U, hb);
    for (int j = 0; j < 16; j += 4)
        poly_block(h, &pk, ks1[j]^PT[j], ks1[j+1]^PT[j+1], ks1[j+2]^PT[j+2], ks1[j+3]^PT[j+3], hb);
    for (int j = 0; j < 12; j += 4)
        poly_block(h, &pk, ks2[j]^PT[16+j], ks2[j+1]^PT[17+j], ks2[j+2]^PT[18+j], ks2[j+3]^PT[19+j], hb);
    poly_block(h, &pk, (ks2[12] ^ PT[28]) & 0xFFFFU, 0U, 0U, 0U, hb);
    poly_block(h, &pk, 12U, 0U, 114U, 0U, hb);
    poly_finish(h, &pk, tag);
    uint32_t d = (tag[0]^0x590BE11AU) | (tag[1]^0x6AE2094FU)
               | (tag[2]^0xCB2E907EU) | (tag[3]^0x910660D0U);
    return d == 0U;
}

static void run_w1_chacha_poly(uint64_t n) {
    int vec_ok = verify_rfc8439_vec();
    uint32_t t[4] = { 0x10203040U, 0x50607080U, 0x90A0B0C0U, 0xD0E0F001U };
    const uint64_t hb = 1ULL << 24;
    for (uint64_t i = 0; i < n; ++i) {
        uint32_t st[16] = {
            CC_C[0], CC_C[1], CC_C[2], CC_C[3],
            t[0], t[1], t[2], t[3],
            t[0]^0xA5A55A5AU, t[1]^0x3C3CC3C3U, t[2]^0xF0F00F0FU, t[3]^0x13579BDFU,
            0U, (uint32_t)i, t[0], t[1]
        };
        uint32_t blk0[16], ks[16], tag[4];
        cc_block(st, blk0);
        st[12] = 1U; cc_block(st, ks);
        PolyKey pk; poly_init(&pk, blk0);
        uint64_t h[5] = { 0, 0, 0, 0, 0 };
        poly_block(h, &pk, (uint32_t)i + 0x11223344U, 0x55667788U, 0x99AABBCCU, 0xDDEEFF00U, hb);
        for (int j = 0; j < 16; j += 4) {
            poly_block(
                h, &pk,
                ks[j] ^ ((uint32_t)i + (uint32_t)(j + 1)),
                ks[j+1] ^ ((uint32_t)i + (uint32_t)(j + 2)),
                ks[j+2] ^ ((uint32_t)i + (uint32_t)(j + 3)),
                ks[j+3] ^ ((uint32_t)i + (uint32_t)(j + 4)),
                hb
            );
        }
        poly_block(h, &pk, 16U, 0U, 64U, 0U, hb);
        poly_finish(h, &pk, tag);
        for (int k = 0; k < 4; ++k) t[k] ^= tag[k];
    }
    printf("w1_chacha20_poly1305 n=%llu vec_ok=%d tag=", (unsigned long long)n, vec_ok);
    for (int k = 0; k < 4; ++k) print_hex32_le(t[k]);
    putchar('\n');
}

/* --- Workload 2: BLAKE3 Cryptographic Hash --- */

static const uint32_t B3_IV[8] = {
    0x6A09E667U, 0xBB67AE85U, 0x3C6EF372U, 0xA54FF53AU,
    0x510E527FU, 0x9B05688CU, 0x1F83D9ABU, 0x5BE0CD19U
};

static const uint8_t B3_PERM[16] = { 2,6,3,10,7,0,4,13,1,11,12,5,9,14,15,8 };

static void b3_g(uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d, uint32_t mx, uint32_t my) {
    *a = *a + *b + mx; *d = rotr32(*d ^ *a, 16);
    *c = *c + *d;      *b = rotr32(*b ^ *c, 12);
    *a = *a + *b + my; *d = rotr32(*d ^ *a, 8);
    *c = *c + *d;      *b = rotr32(*b ^ *c, 7);
}

static void b3_compress(
    const uint32_t cv[8], const uint32_t msg_in[16],
    uint32_t ctr_lo, uint32_t ctr_hi, uint32_t blen, uint32_t fl, uint32_t out[8]
) {
    uint32_t s[16], m[16], t[16];
    for (int i = 0; i < 8; ++i) s[i] = cv[i];
    s[8] = B3_IV[0]; s[9] = B3_IV[1]; s[10] = B3_IV[2]; s[11] = B3_IV[3];
    s[12] = ctr_lo; s[13] = ctr_hi; s[14] = blen; s[15] = fl;
    memcpy(m, msg_in, sizeof(m));
    for (int r = 0; r < 7; ++r) {
        b3_g(&s[0], &s[4], &s[8],  &s[12], m[0],  m[1]);
        b3_g(&s[1], &s[5], &s[9],  &s[13], m[2],  m[3]);
        b3_g(&s[2], &s[6], &s[10], &s[14], m[4],  m[5]);
        b3_g(&s[3], &s[7], &s[11], &s[15], m[6],  m[7]);
        b3_g(&s[0], &s[5], &s[10], &s[15], m[8],  m[9]);
        b3_g(&s[1], &s[6], &s[11], &s[12], m[10], m[11]);
        b3_g(&s[2], &s[7], &s[8],  &s[13], m[12], m[13]);
        b3_g(&s[3], &s[4], &s[9],  &s[14], m[14], m[15]);
        if (r < 6) {
            for (int i = 0; i < 16; ++i) t[i] = m[B3_PERM[i]];
            memcpy(m, t, sizeof(m));
        }
    }
    for (int i = 0; i < 8; ++i) out[i] = s[i] ^ s[i + 8];
}

static void run_w2_blake3(uint64_t n) {
    uint32_t z[16] = { 0 }, d[8];
    b3_compress(B3_IV, z, 0U, 0U, 0U, 11U, d);
    static const uint32_t EXP[8] = {
        0xB94913AFU, 0xA6A1F9F5U, 0xEA4D40A0U, 0x49C9DC36U,
        0xC925CB9BU, 0xB712C1ADU, 0xCA939ACCU, 0x62321FE4U
    };
    uint32_t diff = 0;
    for (int i = 0; i < 8; ++i) diff |= (d[i] ^ EXP[i]);
    int vec_ok = (diff == 0U);
    uint32_t cv[8];
    memcpy(cv, B3_IV, sizeof(cv));
    for (uint64_t i = 0; i < n; ++i) {
        uint32_t msg[16] = {
            cv[0], cv[1], cv[2], cv[3], cv[4], cv[5], cv[6], cv[7],
            (uint32_t)i + 0x01020304U, (uint32_t)i + 0x05060708U,
            (uint32_t)i + 0x090A0B0CU, (uint32_t)i + 0x0D0E0F10U,
            cv[0] ^ (uint32_t)i, cv[1] ^ (uint32_t)i,
            cv[2] ^ (uint32_t)i, cv[3] ^ (uint32_t)i
        };
        uint32_t nxt[8];
        b3_compress(cv, msg, (uint32_t)i, 0U, 64U, 11U, nxt);
        memcpy(cv, nxt, sizeof(cv));
    }
    printf("w2_blake3 n=%llu vec_ok=%d hash=", (unsigned long long)n, vec_ok);
    for (int i = 0; i < 8; ++i) print_hex32_le(cv[i]);
    putchar('\n');
}

/* --- Workload 3: RFC 7748 X25519 (Curve25519 ECDH, Ref10 10-Limb) --- */

typedef int64_t Fe[10];

static void fe_add(Fe out, const Fe a, const Fe b) {
    for (int i = 0; i < 10; ++i) out[i] = a[i] + b[i];
}
static void fe_sub(Fe out, const Fe a, const Fe b) {
    for (int i = 0; i < 10; ++i) out[i] = a[i] - b[i];
}

static void fe_carry(Fe h) {
    int64_t c;
    c = (h[0] + (1LL << 25)) >> 26; h[1] += c; h[0] -= c << 26;
    c = (h[4] + (1LL << 25)) >> 26; h[5] += c; h[4] -= c << 26;
    c = (h[1] + (1LL << 24)) >> 25; h[2] += c; h[1] -= c << 25;
    c = (h[5] + (1LL << 24)) >> 25; h[6] += c; h[5] -= c << 25;
    c = (h[2] + (1LL << 25)) >> 26; h[3] += c; h[2] -= c << 26;
    c = (h[6] + (1LL << 25)) >> 26; h[7] += c; h[6] -= c << 26;
    c = (h[3] + (1LL << 24)) >> 25; h[4] += c; h[3] -= c << 25;
    c = (h[7] + (1LL << 24)) >> 25; h[8] += c; h[7] -= c << 25;
    c = (h[4] + (1LL << 25)) >> 26; h[5] += c; h[4] -= c << 26;
    c = (h[8] + (1LL << 25)) >> 26; h[9] += c; h[8] -= c << 26;
    c = (h[9] + (1LL << 24)) >> 25; h[0] += c * 19; h[9] -= c << 25;
    c = (h[0] + (1LL << 25)) >> 26; h[1] += c; h[0] -= c << 26;
}

static void fe_mul(Fe out, const Fe f, const Fe g) {
    int64_t f1_2 = 2*f[1], f3_2 = 2*f[3], f5_2 = 2*f[5], f7_2 = 2*f[7], f9_2 = 2*f[9];
    int64_t g1 = 19*g[1], g2 = 19*g[2], g3 = 19*g[3], g4 = 19*g[4], g5 = 19*g[5];
    int64_t g6 = 19*g[6], g7 = 19*g[7], g8 = 19*g[8], g9 = 19*g[9];
    Fe h;
    h[0] = f[0]*g[0]+f1_2*g9+f[2]*g8+f3_2*g7+f[4]*g6+f5_2*g5+f[6]*g4+f7_2*g3+f[8]*g2+f9_2*g1;
    h[1] = f[0]*g[1]+f[1]*g[0]+f[2]*g9+f[3]*g8+f[4]*g7+f[5]*g6+f[6]*g5+f[7]*g4+f[8]*g3+f[9]*g2;
    h[2] = f[0]*g[2]+f1_2*g[1]+f[2]*g[0]+f3_2*g9+f[4]*g8+f5_2*g7+f[6]*g6+f7_2*g5+f[8]*g4+f9_2*g3;
    h[3] = f[0]*g[3]+f[1]*g[2]+f[2]*g[1]+f[3]*g[0]+f[4]*g9+f[5]*g8+f[6]*g7+f[7]*g6+f[8]*g5+f[9]*g4;
    h[4] = f[0]*g[4]+f1_2*g[3]+f[2]*g[2]+f3_2*g[1]+f[4]*g[0]+f5_2*g9+f[6]*g8+f7_2*g7+f[8]*g6+f9_2*g5;
    h[5] = f[0]*g[5]+f[1]*g[4]+f[2]*g[3]+f[3]*g[2]+f[4]*g[1]+f[5]*g[0]+f[6]*g9+f[7]*g8+f[8]*g7+f[9]*g6;
    h[6] = f[0]*g[6]+f1_2*g[5]+f[2]*g[4]+f3_2*g[3]+f[4]*g[2]+f5_2*g[1]+f[6]*g[0]+f7_2*g9+f[8]*g8+f9_2*g7;
    h[7] = f[0]*g[7]+f[1]*g[6]+f[2]*g[5]+f[3]*g[4]+f[4]*g[3]+f[5]*g[2]+f[6]*g[1]+f[7]*g[0]+f[8]*g9+f[9]*g8;
    h[8] = f[0]*g[8]+f1_2*g[7]+f[2]*g[6]+f3_2*g[5]+f[4]*g[4]+f5_2*g[3]+f[6]*g[2]+f7_2*g[1]+f[8]*g[0]+f9_2*g9;
    h[9] = f[0]*g[9]+f[1]*g[8]+f[2]*g[7]+f[3]*g[6]+f[4]*g[5]
         + f[5]*g[4]+f[6]*g[3]+f[7]*g[2]+f[8]*g[1]+f[9]*g[0];
    fe_carry(h);
    memcpy(out, h, sizeof(Fe));
}

static void fe_sq_n(Fe out, const Fe in, int cnt) {
    Fe x; memcpy(x, in, sizeof(Fe));
    for (int i = 0; i < cnt; ++i) fe_mul(x, x, x);
    memcpy(out, x, sizeof(Fe));
}

static void fe_cswap(Fe a, Fe b, int bit) {
    int64_t m = -(int64_t)(bit & 1);
    for (int i = 0; i < 10; ++i) {
        int64_t t = m & (a[i] ^ b[i]);
        a[i] ^= t; b[i] ^= t;
    }
}

static void fe_invert(Fe out, const Fe z) {
    Fe z2, z9, z11, t0, t1, t2, t3, t4, t5, t6, t7, t8;
    fe_mul(z2, z, z);
    fe_sq_n(t0, z2, 2); fe_mul(z9, t0, z);
    fe_mul(z11, z9, z2);
    fe_mul(t1, z11, z11); fe_mul(t1, t1, z9);
    fe_sq_n(t2, t1, 5); fe_mul(t2, t2, t1);
    fe_sq_n(t3, t2, 10); fe_mul(t3, t3, t2);
    fe_sq_n(t4, t3, 20); fe_mul(t4, t4, t3);
    fe_sq_n(t5, t4, 10); fe_mul(t5, t5, t2);
    fe_sq_n(t6, t5, 50); fe_mul(t6, t6, t5);
    fe_sq_n(t7, t6, 100); fe_mul(t7, t7, t6);
    fe_sq_n(t8, t7, 50); fe_mul(t8, t8, t5);
    fe_sq_n(t0, t8, 5); fe_mul(out, t0, z11);
}

static void fe_from_w8(Fe h, const uint32_t u[8]) {
    uint32_t u7 = u[7] & 0x7FFFFFFFU;
    h[0] = u[0] & 0x3FFFFFFU;
    h[1] = ((u[0] >> 26) | ((uint64_t)u[1] << 6)) & 0x1FFFFFFU;
    h[2] = ((u[1] >> 19) | ((uint64_t)u[2] << 13)) & 0x3FFFFFFU;
    h[3] = ((u[2] >> 13) | ((uint64_t)u[3] << 19)) & 0x1FFFFFFU;
    h[4] = (u[3] >> 6) & 0x3FFFFFFU;
    h[5] = u[4] & 0x1FFFFFFU;
    h[6] = ((u[4] >> 25) | ((uint64_t)u[5] << 7)) & 0x3FFFFFFU;
    h[7] = ((u[5] >> 19) | ((uint64_t)u[6] << 13)) & 0x1FFFFFFU;
    h[8] = ((u[6] >> 12) | ((uint64_t)u7 << 20)) & 0x3FFFFFFU;
    h[9] = (u7 >> 6) & 0x1FFFFFFU;
    fe_carry(h);
}

static void fe_to_w8(uint32_t out[8], const Fe in) {
    Fe r; memcpy(r, in, sizeof(Fe));
    fe_carry(r);
    int64_t q = (r[0] + 19) >> 26;
    for (int i = 1; i < 10; ++i) q = (r[i] + q) >> ((i & 1) ? 25 : 26);
    r[0] += 19 * q;
    for (int i = 0; i < 9; ++i) {
        int sh = (i & 1) ? 25 : 26;
        int64_t c = r[i] >> sh;
        r[i] -= c << sh;
        r[i + 1] += c;
    }
    r[9] -= (r[9] >> 25) << 25;
    out[0] = (uint32_t)(r[0] | (r[1] << 26));
    out[1] = (uint32_t)((r[1] >> 6) | (r[2] << 19));
    out[2] = (uint32_t)((r[2] >> 13) | (r[3] << 13));
    out[3] = (uint32_t)((r[3] >> 19) | (r[4] << 6));
    out[4] = (uint32_t)(r[5] | (r[6] << 25));
    out[5] = (uint32_t)((r[6] >> 7) | (r[7] << 19));
    out[6] = (uint32_t)((r[7] >> 13) | (r[8] << 12));
    out[7] = (uint32_t)((r[8] >> 20) | (r[9] << 6));
}

static void x25519(uint32_t out[8], const uint32_t k_in[8], const uint32_t u_in[8]) {
    uint32_t k[8]; memcpy(k, k_in, sizeof(k));
    k[0] &= 0xFFFFFFF8U; k[7] = (k[7] & 0x7FFFFFFFU) | 0x40000000U;
    Fe x1, x2 = {1}, z2 = {0}, x3, z3 = {1};
    fe_from_w8(x1, u_in); memcpy(x3, x1, sizeof(Fe));
    int swap = 0;
    for (int pos = 254; pos >= 0; --pos) {
        int kt = (int)((k[pos >> 5] >> (pos & 31)) & 1U);
        fe_cswap(x2, x3, swap ^ kt); fe_cswap(z2, z3, swap ^ kt);
        swap = kt;
        Fe a, aa, b, bb, e, c, d, da, cb, tmp, e24;
        fe_add(a, x2, z2); fe_mul(aa, a, a);
        fe_sub(b, x2, z2); fe_mul(bb, b, b);
        fe_sub(e, aa, bb);
        fe_add(c, x3, z3); fe_sub(d, x3, z3);
        fe_mul(da, d, a); fe_mul(cb, c, b);
        fe_add(tmp, da, cb); fe_mul(x3, tmp, tmp);
        fe_sub(tmp, da, cb); fe_mul(tmp, tmp, tmp); fe_mul(z3, x1, tmp);
        fe_mul(x2, aa, bb);
        for (int i = 0; i < 10; ++i) e24[i] = e[i] * 121665LL;
        fe_carry(e24);
        fe_add(tmp, aa, e24); fe_mul(z2, e, tmp);
    }
    fe_cswap(x2, x3, swap); fe_cswap(z2, z3, swap);
    Fe inv, res; fe_invert(inv, z2); fe_mul(res, x2, inv);
    fe_to_w8(out, res);
}

static void run_w3_x25519(uint64_t n) {
    static const uint32_t ALICE[8] = {
        0x0A6D0777U, 0x7DA51873U, 0x72C1163CU, 0x4566B251U,
        0x872F4CDFU, 0x2A99C0EBU, 0xA5FB77B1U, 0x2A2CB91DU
    };
    static const uint32_t EXP[8] = {
        0x09F02085U, 0x54A73089U, 0xDC7D8B74U, 0x5AF73EB4U,
        0x0D3ABF0DU, 0xF41A3826U, 0x8EA9A4EBU, 0x6A4E9BAAU
    };
    uint32_t base9[8] = { 9U, 0, 0, 0, 0, 0, 0, 0 }, pub[8];
    x25519(pub, ALICE, base9);
    uint32_t diff = 0;
    for (int i = 0; i < 8; ++i) diff |= (pub[i] ^ EXP[i]);
    int vec_ok = (diff == 0U);
    uint32_t k[8] = { 9U, 0, 0, 0, 0, 0, 0, 0 }, u[8] = { 9U, 0, 0, 0, 0, 0, 0, 0 }, nxt[8];
    for (uint64_t i = 0; i < n; ++i) {
        x25519(nxt, k, u);
        memcpy(u, k, sizeof(u));
        memcpy(k, nxt, sizeof(k));
    }
    printf("w3_x25519 n=%llu vec_ok=%d pub=", (unsigned long long)n, vec_ok);
    for (int i = 0; i < 8; ++i) print_hex32_le(k[i]);
    putchar('\n');
}

int main(int argc, char **argv) {
    const char *mode = (argc >= 2) ? argv[1] : "all";
    const char *arg2 = (argc >= 3) ? argv[2] : "";
    if (strcmp(mode, "--test") == 0) {
        run_w1_chacha_poly(8); run_w2_blake3(16); run_w3_x25519(1);
    } else if (strcmp(mode, "w1") == 0) {
        run_w1_chacha_poly(parse_u64_arg(arg2, 2048));
    } else if (strcmp(mode, "w2") == 0) {
        run_w2_blake3(parse_u64_arg(arg2, 4096));
    } else if (strcmp(mode, "w3") == 0) {
        run_w3_x25519(parse_u64_arg(arg2, 64));
    } else {
        run_w1_chacha_poly(2048); run_w2_blake3(4096); run_w3_x25519(64);
    }
    return 0;
}
