/*
 * lz4_block_codec - Standard LZ4-style hash-table block compressor & streaming
 * decompressor (C11 `-O3 -march=native` reference).
 *
 * Workload (parameter N = argv[1], default 65536, clamped to 16..=65536):
 *   1. Generates a deterministic N-byte structured payload mixing repeating
 *      telemetry headers, periodic RLE bursts (exercising offset=1 overlapping
 *      matches), and LCG-mixed literal tails.
 *   2. Compresses with a 4096-entry Knuth-hash LZ4 block encoder.
 *   3. Decompresses with a streaming LZ4 block decoder (supporting overlapping
 *      match copies) and verifies byte-for-byte roundtrip equality.
 *   4. Emits canonical line:
 *      n=<N> comp=<comp_len> permille=<permille> ok=<1|0> comp_chk=<8-hex> dec_chk=<8-hex>\n
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_N 65536
#define MIN_N 16
#define MAX_N 65536

#define HASH_SIZE 4096
#define HASH_MASK 4095U
#define HASH_MUL UINT32_C(2654435761)
#define HASH_SHIFT 20U

#define MIN_MATCH 4
#define LAST_LITERALS 5
#define MFLIMIT 12
#define MAX_OFFSET 65535

#define FNV1A_OFFSET_32 UINT32_C(0x811C9DC5)
#define FNV1A_PRIME_32 UINT32_C(0x01000193)

static const char HDR_PREFIX[32] = "ZED-LZ4-FRAME|node=00|seq=0000| ";

static uint8_t payload_byte(int idx) {
    int rec = idx / 64;
    int off = idx % 64;
    if (off < 32) {
        if (off == 20) {
            return (uint8_t)('0' + (rec % 4));
        }
        if (off == 29) {
            int nib = rec % 16;
            return (uint8_t)(nib < 10 ? ('0' + nib) : ('a' + (nib - 10)));
        }
        return (uint8_t)HDR_PREFIX[off];
    }
    if (off < 44) {
        return (uint8_t)('A' + (rec % 8));
    }
    if (off < 48) {
        static const char MID[4] = "|val";
        return (uint8_t)MID[off - 44];
    }
    return (uint8_t)(32 + ((rec * 37 + off * 13 + (rec / 4) * 7) % 95));
}

static uint32_t read_u32_le(const uint8_t *src, int pos) {
    return (uint32_t)src[pos]
        | ((uint32_t)src[pos + 1] << 8)
        | ((uint32_t)src[pos + 2] << 16)
        | ((uint32_t)src[pos + 3] << 24);
}

static uint32_t hash4(uint32_t w) {
    return ((w * HASH_MUL) >> HASH_SHIFT) & HASH_MASK;
}

static int emit_ext_len(uint8_t *out, int op, int rem) {
    while (rem >= 255) {
        out[op++] = 255U;
        rem -= 255;
    }
    out[op++] = (uint8_t)rem;
    return op;
}

static int emit_literals_final(const uint8_t *src, int anchor, int n, uint8_t *out, int op) {
    int lit_len = n - anchor;
    int tok_lit = (lit_len < 15) ? lit_len : 15;
    out[op++] = (uint8_t)(tok_lit << 4);
    if (lit_len >= 15) {
        op = emit_ext_len(out, op, lit_len - 15);
    }
    for (int i = 0; i < lit_len; ++i) {
        out[op++] = src[anchor + i];
    }
    return op;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static int lz4_compress(const uint8_t *src, int n, uint8_t *out) {
    int op = 0;
    if (n < MFLIMIT) {
        return emit_literals_final(src, 0, n, out, op);
    }

    int ht[HASH_SIZE];
    for (int i = 0; i < HASH_SIZE; ++i) {
        ht[i] = -1;
    }

    int limit = n - MFLIMIT;
    int match_limit = n - LAST_LITERALS;
    int pos = 0;
    int anchor = 0;

    while (pos <= limit) {
        uint32_t cur4 = read_u32_le(src, pos);
        uint32_t h = hash4(cur4);
        int cand = ht[h];
        ht[h] = pos;

        if (cand >= 0 && (pos - cand) <= MAX_OFFSET && read_u32_le(src, cand) == cur4) {
            int ml = MIN_MATCH;
            while (pos + ml < match_limit && src[cand + ml] == src[pos + ml]) {
                ++ml;
            }
            int lit_len = pos - anchor;
            int ml_extra = ml - MIN_MATCH;
            int tok_lit = (lit_len < 15) ? lit_len : 15;
            int tok_ml = (ml_extra < 15) ? ml_extra : 15;
            out[op++] = (uint8_t)((tok_lit << 4) | tok_ml);
            if (lit_len >= 15) {
                op = emit_ext_len(out, op, lit_len - 15);
            }
            for (int i = 0; i < lit_len; ++i) {
                out[op++] = src[anchor + i];
            }
            int offset = pos - cand;
            out[op++] = (uint8_t)(offset & 255);
            out[op++] = (uint8_t)((offset >> 8) & 255);
            if (ml_extra >= 15) {
                op = emit_ext_len(out, op, ml_extra - 15);
            }
            pos += ml;
            anchor = pos;
        } else {
            ++pos;
        }
    }

    return emit_literals_final(src, anchor, n, out, op);
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static int lz4_decompress(const uint8_t *comp, int comp_len, uint8_t *out, int max_out) {
    int ip = 0;
    int op = 0;
    while (ip < comp_len) {
        uint8_t tok = comp[ip++];
        int lit_len = (int)(tok >> 4);
        if (lit_len == 15) {
            uint8_t ext = 255;
            while (ext == 255 && ip < comp_len) {
                ext = comp[ip++];
                lit_len += (int)ext;
            }
        }
        for (int i = 0; i < lit_len && ip < comp_len && op < max_out; ++i) {
            out[op++] = comp[ip++];
        }
        if (ip >= comp_len) {
            break;
        }
        int offset = (int)comp[ip] | ((int)comp[ip + 1] << 8);
        ip += 2;
        int ml = (int)(tok & 15U) + MIN_MATCH;
        if ((tok & 15U) == 15U) {
            uint8_t ext = 255;
            while (ext == 255 && ip < comp_len) {
                ext = comp[ip++];
                ml += (int)ext;
            }
        }
        int match_pos = op - offset;
        for (int i = 0; i < ml && op < max_out; ++i) {
            out[op++] = out[match_pos + i];
        }
    }
    return op;
}

static uint32_t fnv1a_u8(const uint8_t *buf, int len) {
    uint32_t h = FNV1A_OFFSET_32;
    for (int i = 0; i < len; ++i) {
        h = (h ^ (uint32_t)buf[i]) * FNV1A_PRIME_32;
    }
    return h;
}

int main(int argc, char **argv) {
    int n = (argc > 1) ? atoi(argv[1]) : DEFAULT_N;
    if (n < MIN_N) {
        n = MIN_N;
    }
    if (n > MAX_N) {
        n = MAX_N;
    }

    int max_comp = n + (n / 255) + 64;
    uint8_t *src = (uint8_t *)malloc((size_t)n);
    uint8_t *comp = (uint8_t *)malloc((size_t)max_comp);
    uint8_t *dec = (uint8_t *)malloc((size_t)n);
    if (!src || !comp || !dec) {
        free(dec);
        free(comp);
        free(src);
        return 1;
    }

    for (int i = 0; i < n; ++i) {
        src[i] = payload_byte(i);
    }

    int comp_len = lz4_compress(src, n, comp);
    int dec_len = lz4_decompress(comp, comp_len, dec, n);

    uint32_t comp_chk = fnv1a_u8(comp, comp_len);
    uint32_t dec_chk = fnv1a_u8(dec, dec_len);
    int ok = (dec_len == n && memcmp(src, dec, (size_t)n) == 0) ? 1 : 0;
    int permille = (comp_len * 1000) / n;

    printf(
        "n=%d comp=%d permille=%d ok=%d comp_chk=%08" PRIx32 " dec_chk=%08" PRIx32 "\n",
        n, comp_len, permille, ok, comp_chk, dec_chk
    );

    free(dec);
    free(comp);
    free(src);
    return ok ? 0 : 1;
}
