#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HASH_MASK 0x00FFFFFFFFFFFFFFULL
#define ADLER_MOD 65521U
#define ADLER_NMAX 5552U

static uint64_t mix_hash(uint64_t h, uint64_t x) {
    return ((h * 31ULL) + x) & HASH_MASK;
}

static uint32_t lcg_next(uint32_t s) {
    return (uint32_t)(((uint64_t)s * 1103515245ULL + 12345ULL) & 0x7FFFFFFFULL);
}

/* ---------- Workload 1: Varint Encode/Decode Stream (1-to-10-byte) ---------- */

static size_t encode_varint_u64(uint8_t *dst, uint64_t v) {
    size_t n = 0;
    while (v >= 0x80ULL) {
        dst[n++] = (uint8_t)((v & 0x7FULL) | 0x80ULL);
        v >>= 7;
    }
    dst[n++] = (uint8_t)v;
    return n;
}

static uint64_t gen_varint_val(size_t i) {
    uint64_t x = ((uint64_t)i * 2654435761ULL + 17ULL) & 0xFFFFFFFFULL;
    size_t tier = i & 7U;
    switch (tier) {
        case 0: return x & 0x7FULL;                     /* 1 byte */
        case 1: return (x & 0x3FFFULL) | 0x80ULL;       /* 2 bytes */
        case 2: return (x & 0x1FFFFFULL) | 0x4000ULL;   /* 3 bytes */
        case 3: return (x & 0xFFFFFFFULL) | 0x200000ULL;/* 4 bytes */
        case 4: return ((x << 7) | 0x10000000ULL) & 0x7FFFFFFFFULL;           /* 5 bytes */
        case 5: return ((x << 14) | 0x800000000ULL) & 0x3FFFFFFFFFFULL;       /* 6 bytes */
        case 6: return ((x << 28) | 0x1000000000000ULL) & 0xFFFFFFFFFFFFFFULL;/* 8 bytes */
        default: return 0x8000000000000000ULL | (x << 16) | (uint64_t)(i & 0xFFFFU); /* 10 bytes */
    }
}

static int run_w1_varint(size_t n) {
    uint8_t *buf = (uint8_t *)malloc(n * 10U + 16U);
    if (!buf) return 1;

    size_t pos = 0;
    for (size_t i = 0; i < n; i++) {
        pos += encode_varint_u64(buf + pos, gen_varint_val(i));
    }

    size_t rpos = 0;
    uint64_t sum = 0;
    uint64_t h = 17;
    for (size_t i = 0; i < n; i++) {
        uint64_t val = 0;
        unsigned shift = 0;
        while (rpos < pos) {
            uint8_t b = buf[rpos++];
            val |= ((uint64_t)(b & 0x7FU)) << shift;
            if ((b & 0x80U) == 0) break;
            shift += 7U;
        }
        uint64_t expected = gen_varint_val(i);
        if (val != expected) {
            free(buf);
            fprintf(stderr, "w1 mismatch at %zu\n", i);
            return 2;
        }
        uint64_t folded = (val ^ (val >> 32)) & 0xFFFFFFFFULL;
        sum = (sum + folded) & HASH_MASK;
        h = mix_hash(h, folded);
    }

    printf("w1 n=%zu bytes=%zu sum=%llu hash=%llu\n",
           n, pos, (unsigned long long)sum, (unsigned long long)h);
    free(buf);
    return 0;
}

/* ---------- Workload 2: CRC32 (IEEE 802.3) & Adler32 (1 MB) ---------- */

static void init_crc32_table(uint32_t tbl[256]) {
    for (uint32_t i = 0; i < 256U; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) {
            c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
        }
        tbl[i] = c;
    }
}

static int run_w2_checksum(size_t n) {
    uint8_t *buf = (uint8_t *)malloc(n);
    if (!buf) return 1;
    for (size_t i = 0; i < n; i++) {
        buf[i] = (uint8_t)((i * 73U + (i >> 5) * 31U + 19U) & 0xFFU);
    }

    uint32_t tbl[256];
    init_crc32_table(tbl);

    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < n; i++) {
        crc = tbl[(crc ^ buf[i]) & 0xFFU] ^ (crc >> 8);
    }
    crc ^= 0xFFFFFFFFU;

    uint32_t s1 = 1U;
    uint32_t s2 = 0U;
    size_t i = 0;
    while (i < n) {
        size_t chunk = (n - i > ADLER_NMAX) ? ADLER_NMAX : (n - i);
        for (size_t j = 0; j < chunk; j++) {
            s1 += buf[i + j];
            s2 += s1;
        }
        s1 %= ADLER_MOD;
        s2 %= ADLER_MOD;
        i += chunk;
    }
    uint32_t adler = (s2 << 16) | s1;

    printf("w2 n=%zu bytes=%zu sum=%u hash=%u\n", n, n, crc, adler);
    free(buf);
    return 0;
}

/* ---------- Workload 3: Base64 & Hex Encode/Decode (256 KB) ---------- */

static const char B64_ENC[65] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char HEX_ENC[17] = "0123456789abcdef";

static int b64_val(uint8_t c) {
    if (c >= 'A' && c <= 'Z') return (int)(c - 'A');
    if (c >= 'a' && c <= 'z') return (int)(c - 'a' + 26);
    if (c >= '0' && c <= '9') return (int)(c - '0' + 52);
    if (c == '+') return 62;
    if (c == '/') return 63;
    return 0;
}

static int hex_val(uint8_t c) {
    if (c >= '0' && c <= '9') return (int)(c - '0');
    if (c >= 'a' && c <= 'f') return (int)(c - 'a' + 10);
    return 0;
}

static int run_w3_b64_hex(size_t n) {
    size_t b64_cap = ((n + 2U) / 3U) * 4U;
    size_t hex_cap = n * 2U;
    uint8_t *src = (uint8_t *)malloc(n);
    uint8_t *b64 = (uint8_t *)malloc(b64_cap + 4U);
    uint8_t *b64_dec = (uint8_t *)malloc(n + 4U);
    uint8_t *hex = (uint8_t *)malloc(hex_cap + 4U);
    uint8_t *hex_dec = (uint8_t *)malloc(n + 4U);
    if (!src || !b64 || !b64_dec || !hex || !hex_dec) return 1;

    for (size_t i = 0; i < n; i++) {
        src[i] = (uint8_t)((i * 131U + (i >> 3) * 17U + 7U) & 0xFFU);
    }

    size_t bo = 0;
    size_t i = 0;
    while (i + 3U <= n) {
        uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8) | src[i + 2];
        b64[bo++] = (uint8_t)B64_ENC[(v >> 18) & 63U];
        b64[bo++] = (uint8_t)B64_ENC[(v >> 12) & 63U];
        b64[bo++] = (uint8_t)B64_ENC[(v >> 6) & 63U];
        b64[bo++] = (uint8_t)B64_ENC[v & 63U];
        i += 3U;
    }
    if (i < n) {
        size_t rem = n - i;
        uint32_t b0 = src[i];
        uint32_t b1 = (rem == 2U) ? src[i + 1] : 0U;
        uint32_t v = (b0 << 16) | (b1 << 8);
        b64[bo++] = (uint8_t)B64_ENC[(v >> 18) & 63U];
        b64[bo++] = (uint8_t)B64_ENC[(v >> 12) & 63U];
        b64[bo++] = (rem == 2U) ? (uint8_t)B64_ENC[(v >> 6) & 63U] : (uint8_t)'=';
        b64[bo++] = (uint8_t)'=';
    }

    size_t bd = 0;
    for (size_t p = 0; p + 4U <= bo; p += 4U) {
        int c0 = b64_val(b64[p]);
        int c1 = b64_val(b64[p + 1]);
        int c2 = (b64[p + 2] == '=') ? 0 : b64_val(b64[p + 2]);
        int c3 = (b64[p + 3] == '=') ? 0 : b64_val(b64[p + 3]);
        uint32_t v = ((uint32_t)c0 << 18) | ((uint32_t)c1 << 12) | ((uint32_t)c2 << 6) | (uint32_t)c3;
        b64_dec[bd++] = (uint8_t)((v >> 16) & 0xFFU);
        if (b64[p + 2] != '=') b64_dec[bd++] = (uint8_t)((v >> 8) & 0xFFU);
        if (b64[p + 3] != '=') b64_dec[bd++] = (uint8_t)(v & 0xFFU);
    }

    size_t ho = 0;
    for (size_t k = 0; k < n; k++) {
        uint8_t b = src[k];
        hex[ho++] = (uint8_t)HEX_ENC[b >> 4];
        hex[ho++] = (uint8_t)HEX_ENC[b & 0x0FU];
    }

    size_t hd = 0;
    for (size_t k = 0; k < ho; k += 2U) {
        hex_dec[hd++] = (uint8_t)((hex_val(hex[k]) << 4) | hex_val(hex[k + 1]));
    }

    size_t matched = 0;
    uint64_t h = 23;
    for (size_t k = 0; k < n; k++) {
        if (b64_dec[k] == src[k]) matched++;
        if (hex_dec[k] == src[k]) matched++;
    }
    for (size_t k = 0; k < bo; k += 7U) h = mix_hash(h, b64[k]);
    for (size_t k = 0; k < ho; k += 7U) h = mix_hash(h, hex[k]);

    printf("w3 n=%zu bytes=%zu sum=%zu hash=%llu\n",
           n, bo + ho, matched, (unsigned long long)h);
    free(src); free(b64); free(b64_dec); free(hex); free(hex_dec);
    return (matched == 2U * n && bd == n && hd == n) ? 0 : 2;
}

/* ---------- Workload 4: JSON String Escaping & UTF-8 Validation (256 KB) ---------- */

static size_t build_utf8_json_corpus(uint8_t *buf, size_t n) {
    uint32_t rng = 135792468U;
    size_t p = 0;
    while (p < n) {
        rng = lcg_next(rng);
        uint32_t kind = rng % 20U;
        if (kind < 16U) {
            buf[p++] = (uint8_t)(32U + (rng % 94U));
        } else if (kind == 16U) {
            static const uint8_t esc[6] = {'"', '\\', '\n', '\t', '\r', 0x07};
            buf[p++] = esc[(rng >> 4) % 6U];
        } else if (kind == 17U && p + 2U <= n) {
            buf[p++] = 0xC3U;
            buf[p++] = (uint8_t)(0x80U + (rng % 48U));
        } else if (kind == 18U && p + 3U <= n) {
            buf[p++] = 0xE2U;
            buf[p++] = 0x82U;
            buf[p++] = (uint8_t)(0x80U + (rng % 48U));
        } else if (p + 4U <= n) {
            buf[p++] = 0xF0U;
            buf[p++] = 0x9FU;
            buf[p++] = 0x98U;
            buf[p++] = (uint8_t)(0x80U + (rng % 48U));
        } else {
            buf[p++] = (uint8_t)'a';
        }
    }
    return p;
}

static size_t validate_utf8_count(const uint8_t *buf, size_t n) {
    size_t i = 0;
    size_t cp = 0;
    while (i < n) {
        uint8_t b0 = buf[i];
        if (b0 < 0x80U) {
            i += 1U;
            cp += 1U;
        } else if (b0 >= 0xC2U && b0 <= 0xDFU) {
            if (i + 1U >= n) return 0;
            uint8_t b1 = buf[i + 1U];
            if ((b1 & 0xC0U) != 0x80U) return 0;
            i += 2U;
            cp += 1U;
        } else if (b0 >= 0xE0U && b0 <= 0xEFU) {
            if (i + 2U >= n) return 0;
            uint8_t b1 = buf[i + 1U], b2 = buf[i + 2U];
            if ((b1 & 0xC0U) != 0x80U || (b2 & 0xC0U) != 0x80U) return 0;
            if (b0 == 0xE0U && b1 < 0xA0U) return 0;
            if (b0 == 0xEDU && b1 >= 0xA0U) return 0;
            i += 3U;
            cp += 1U;
        } else if (b0 >= 0xF0U && b0 <= 0xF4U) {
            if (i + 3U >= n) return 0;
            uint8_t b1 = buf[i + 1U], b2 = buf[i + 2U], b3 = buf[i + 3U];
            if ((b1 & 0xC0U) != 0x80U || (b2 & 0xC0U) != 0x80U || (b3 & 0xC0U) != 0x80U) return 0;
            if (b0 == 0xF0U && b1 < 0x90U) return 0;
            if (b0 == 0xF4U && b1 >= 0x90U) return 0;
            i += 4U;
            cp += 1U;
        } else {
            return 0;
        }
    }
    return cp;
}

static int run_w4_json_utf8(size_t n) {
    uint8_t *src = (uint8_t *)malloc(n);
    uint8_t *out = (uint8_t *)malloc(n * 6U + 16U);
    if (!src || !out) return 1;

    build_utf8_json_corpus(src, n);
    size_t cp = validate_utf8_count(src, n);

    size_t o = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t b = src[i];
        if (b >= 32U && b != '"' && b != '\\') {
            out[o++] = b;
        } else if (b == '"') {
            out[o++] = '\\'; out[o++] = '"';
        } else if (b == '\\') {
            out[o++] = '\\'; out[o++] = '\\';
        } else if (b == '\n') {
            out[o++] = '\\'; out[o++] = 'n';
        } else if (b == '\t') {
            out[o++] = '\\'; out[o++] = 't';
        } else if (b == '\r') {
            out[o++] = '\\'; out[o++] = 'r';
        } else {
            out[o++] = '\\'; out[o++] = 'u'; out[o++] = '0'; out[o++] = '0';
            out[o++] = (uint8_t)HEX_ENC[b >> 4];
            out[o++] = (uint8_t)HEX_ENC[b & 0x0FU];
        }
    }

    uint64_t h = 29;
    for (size_t i = 0; i < o; i += 5U) h = mix_hash(h, out[i]);

    printf("w4 n=%zu bytes=%zu sum=%zu hash=%llu\n",
           n, o, cp, (unsigned long long)h);
    free(src); free(out);
    return (cp > 0) ? 0 : 2;
}

/* ---------- Workload 5: Length-Delimited Wire Framing (C11 2-Pass) ---------- */

static size_t varint_len_u64(uint64_t v) {
    size_t n = 1;
    while (v >= 0x80ULL) {
        v >>= 7;
        n++;
    }
    return n;
}

static int run_w5_framing(size_t n) {
    /* Pass 1: measure total wire size for N nested length-delimited frames */
    size_t total_cap = 0;
    for (size_t i = 0; i < n; i++) {
        uint64_t fid = (uint64_t)i * 7ULL + 13ULL;
        size_t pay_len = 8U + (i % 24U);
        size_t inner_len = 1U + varint_len_u64(fid) + 1U + varint_len_u64(pay_len) + pay_len + 4U;
        size_t outer_len = varint_len_u64(inner_len) + inner_len;
        total_cap += outer_len;
    }

    uint8_t *wire = (uint8_t *)malloc(total_cap + 16U);
    if (!wire) return 1;

    /* Pass 2: forward encode each frame */
    size_t pos = 0;
    for (size_t i = 0; i < n; i++) {
        uint64_t fid = (uint64_t)i * 7ULL + 13ULL;
        size_t pay_len = 8U + (i % 24U);
        size_t inner_len = 1U + varint_len_u64(fid) + 1U + varint_len_u64(pay_len) + pay_len + 4U;
        pos += encode_varint_u64(wire + pos, inner_len);
        wire[pos++] = 0x08U;
        pos += encode_varint_u64(wire + pos, fid);
        wire[pos++] = 0x12U;
        pos += encode_varint_u64(wire + pos, pay_len);
        uint32_t chk = 0x811C9DC5U;
        for (size_t k = 0; k < pay_len; k++) {
            uint8_t b = (uint8_t)((i * 19U + k * 11U + 5U) & 0xFFU);
            wire[pos++] = b;
            chk = (chk ^ b) * 16777619U;
        }
        wire[pos++] = (uint8_t)(chk & 0xFFU);
        wire[pos++] = (uint8_t)((chk >> 8) & 0xFFU);
        wire[pos++] = (uint8_t)((chk >> 16) & 0xFFU);
        wire[pos++] = (uint8_t)((chk >> 24) & 0xFFU);
    }

    uint64_t sum = 0;
    uint64_t h = 37;
    for (size_t k = 0; k < pos; k++) {
        sum = (sum + wire[k]) & HASH_MASK;
        if ((k & 3U) == 0U) h = mix_hash(h, wire[k]);
    }

    printf("w5 n=%zu bytes=%zu sum=%llu hash=%llu\n",
           n, pos, (unsigned long long)sum, (unsigned long long)h);
    free(wire);
    return (pos == total_cap) ? 0 : 2;
}

int main(int argc, char **argv) {
    const char *mode = (argc >= 2) ? argv[1] : "all";
    size_t custom_n = (argc >= 3) ? (size_t)strtoull(argv[2], NULL, 10) : 0U;

    if (strcmp(mode, "--test") == 0) {
        if (run_w1_varint(256U) != 0) return 1;
        if (run_w2_checksum(4096U) != 0) return 1;
        if (run_w3_b64_hex(1024U) != 0) return 1;
        if (run_w4_json_utf8(1024U) != 0) return 1;
        if (run_w5_framing(128U) != 0) return 1;
        return 0;
    }
    if (strcmp(mode, "w1") == 0) return run_w1_varint(custom_n ? custom_n : 100000U);
    if (strcmp(mode, "w2") == 0) return run_w2_checksum(custom_n ? custom_n : 1048576U);
    if (strcmp(mode, "w3") == 0) return run_w3_b64_hex(custom_n ? custom_n : 262144U);
    if (strcmp(mode, "w4") == 0) return run_w4_json_utf8(custom_n ? custom_n : 262144U);
    if (strcmp(mode, "w5") == 0) return run_w5_framing(custom_n ? custom_n : 16384U);

    if (run_w1_varint(100000U) != 0) return 1;
    if (run_w2_checksum(1048576U) != 0) return 1;
    if (run_w3_b64_hex(262144U) != 0) return 1;
    if (run_w4_json_utf8(262144U) != 0) return 1;
    if (run_w5_framing(16384U) != 0) return 1;
    return 0;
}
