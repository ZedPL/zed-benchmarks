/* Idiomatic C11 baseline for `benchmarks/codec_grammar_shootout`:
 *   w1: JSON object stream (`{"id":<d>,"tag":"<alpha>","val":<d>}`)
 *   w2: CSV columnar scan (`<id>,<dept>,<qty>,<price>`)
 *   w3: RFC 9113 HTTP/2 9-byte binary frame header (big-endian)
 *   w4: PKWARE ZIP 46-byte central-directory header (little-endian)
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LCG_MUL 1103515245ULL
#define LCG_INC 12345ULL
#define U31_MASK 0x7FFFFFFFULL
#define HASH_MOD 1000000007ULL
#define HASH_MUL 31ULL
#define MAX_N 2000000ULL

static uint64_t parse_u64_arg(const char *s, uint64_t fallback) {
    if (!s || !*s) return fallback;
    uint64_t acc = 0;
    int saw = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        if (*p >= '0' && *p <= '9') {
            acc = acc * 10ULL + (uint64_t)(*p - '0');
            if (acc > MAX_N) acc = MAX_N;
            saw = 1;
        } else if (saw) {
            break;
        }
    }
    return saw ? acc : fallback;
}

static int is_ascii_alpha(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int parse_digits_span(const char **pp, uint64_t *out) {
    const char *p = *pp;
    if (*p < '0' || *p > '9') return 0;
    uint64_t v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10ULL + (uint64_t)(*p - '0');
        ++p;
    }
    *pp = p;
    *out = v;
    return 1;
}

static int parse_alpha_span(const char **pp, const char **start, size_t *len) {
    const char *p = *pp;
    if (!is_ascii_alpha((unsigned char)*p)) return 0;
    *start = p;
    while (is_ascii_alpha((unsigned char)*p)) ++p;
    *len = (size_t)(p - *start);
    *pp = p;
    return 1;
}

/* Prevent dead-store / store-to-load folding of the serialized wire buffer. */
static inline void wire_barrier(void *buf) {
    __asm__ volatile("" : : "r"(buf) : "memory");
}

/* --- Workload 1: JSON Object Stream --- */

static int parse_json_event(
    const char *buf,
    uint64_t *id_out,
    const char **tag_out,
    size_t *tag_len_out,
    uint64_t *val_out
) {
    const char *p = buf;
    if (strncmp(p, "{\"id\":", 6) != 0) return 0;
    p += 6;
    if (!parse_digits_span(&p, id_out)) return 0;
    if (strncmp(p, ",\"tag\":\"", 8) != 0) return 0;
    p += 8;
    if (!parse_alpha_span(&p, tag_out, tag_len_out)) return 0;
    if (strncmp(p, "\",\"val\":", 8) != 0) return 0;
    p += 8;
    if (!parse_digits_span(&p, val_out)) return 0;
    if (*p != '}' || p[1] != '\0') return 0;
    return 1;
}

static void run_w1_json(uint64_t n) {
    static const char *const TAGS[8] = {
        "alpha", "beta", "gamma", "delta", "omega", "sigma", "kappa", "theta"
    };
    uint64_t dummy_id = 0, dummy_val = 0;
    const char *dummy_tag = NULL;
    size_t dummy_len = 0;
    int err_ok = !parse_json_event(
        "{\"id\":abc,\"tag\":\"x\",\"val\":1}", &dummy_id, &dummy_tag, &dummy_len, &dummy_val
    );

    uint64_t state = 123456789ULL;
    uint64_t valid = 0, sum_val = 0, hash = 0;
    char wire[96];

    for (uint64_t i = 0; i < n; ++i) {
        state = (state * LCG_MUL + LCG_INC) & U31_MASK;
        uint64_t id_num = i + 1;
        const char *tag = TAGS[state & 7ULL];
        uint64_t val_num = (state >> 4) & 4095ULL;
        snprintf(
            wire, sizeof(wire), "{\"id\":%llu,\"tag\":\"%s\",\"val\":%llu}",
            (unsigned long long)id_num, tag, (unsigned long long)val_num
        );
        uint64_t p_id = 0, p_val = 0;
        const char *p_tag = NULL;
        size_t t_len = 0;
        wire_barrier(wire);
        if (!parse_json_event(wire, &p_id, &p_tag, &t_len, &p_val)) {
            p_id = 0; p_val = 0; t_len = 1;
        }
        if (p_id == id_num && p_val == val_num) ++valid;
        sum_val += p_val;
        hash = (hash * HASH_MUL + p_id + p_val * 7ULL + (uint64_t)t_len) % HASH_MOD;
    }
    printf(
        "w1_json n=%llu valid=%llu sum=%llu err_ok=%d hash=%llu\n",
        (unsigned long long)n, (unsigned long long)valid,
        (unsigned long long)sum_val, err_ok, (unsigned long long)hash
    );
}

/* --- Workload 2: CSV Columnar Scan --- */

static int parse_csv_row(
    const char *buf,
    uint64_t *id_out,
    const char **dept_out,
    size_t *dept_len_out,
    uint64_t *qty_out,
    uint64_t *price_out
) {
    const char *p = buf;
    if (!parse_digits_span(&p, id_out) || *p != ',') return 0;
    ++p;
    if (!parse_alpha_span(&p, dept_out, dept_len_out) || *p != ',') return 0;
    ++p;
    if (!parse_digits_span(&p, qty_out) || *p != ',') return 0;
    ++p;
    if (!parse_digits_span(&p, price_out) || *p != '\0') return 0;
    return 1;
}

static void run_w2_csv(uint64_t n) {
    static const char *const DEPTS[4] = { "eng", "ops", "sales", "core" };
    uint64_t di = 0, dq = 0, dp = 0;
    const char *dd = NULL;
    size_t dl = 0;
    int err_ok = !parse_csv_row("1,eng,bad,99", &di, &dd, &dl, &dq, &dp);

    uint64_t state = 246813579ULL;
    uint64_t total_rev = 0, eng_rev = 0, min_p = 999999ULL, max_p = 0, hash = 0;
    char wire[96];

    for (uint64_t i = 0; i < n; ++i) {
        state = (state * LCG_MUL + LCG_INC) & U31_MASK;
        const char *dept = DEPTS[state & 3ULL];
        uint64_t qty = ((state >> 3) & 63ULL) + 1ULL;
        uint64_t price = ((state >> 9) & 1023ULL) + 10ULL;
        snprintf(
            wire, sizeof(wire), "%llu,%s,%llu,%llu",
            (unsigned long long)(i + 1), dept,
            (unsigned long long)qty, (unsigned long long)price
        );
        uint64_t p_id = 0, p_qty = 0, p_price = 0;
        const char *p_dept = NULL;
        size_t d_len = 0;
        wire_barrier(wire);
        if (!parse_csv_row(wire, &p_id, &p_dept, &d_len, &p_qty, &p_price)) {
            p_qty = 0; p_price = 0; p_dept = "e"; d_len = 1;
        }
        uint64_t rev = p_qty * p_price;
        total_rev += rev;
        if (d_len == 3 && memcmp(p_dept, "eng", 3) == 0) eng_rev += rev;
        if (p_price < min_p) min_p = p_price;
        if (p_price > max_p) max_p = p_price;
        hash = (hash * HASH_MUL + rev + (uint64_t)d_len) % HASH_MOD;
    }
    uint64_t out_min = (n == 0) ? 0ULL : min_p;
    printf(
        "w2_csv n=%llu rev=%llu eng=%llu min=%llu max=%llu err_ok=%d hash=%llu\n",
        (unsigned long long)n, (unsigned long long)total_rev, (unsigned long long)eng_rev,
        (unsigned long long)out_min, (unsigned long long)max_p, err_ok, (unsigned long long)hash
    );
}

/* --- Workload 3: HTTP/2 9-Byte Binary Frame Header (RFC 9113) --- */

typedef struct {
    uint8_t len_hi;
    uint16_t len_lo;
    uint8_t frame_type;
    uint8_t flags;
    uint32_t stream_id;
} Http2FrameHdr;

static void encode_h2(const Http2FrameHdr *h, uint8_t out[9]) {
    out[0] = h->len_hi;
    out[1] = (uint8_t)(h->len_lo >> 8);
    out[2] = (uint8_t)(h->len_lo & 0xFFU);
    out[3] = h->frame_type;
    out[4] = h->flags;
    out[5] = (uint8_t)(h->stream_id >> 24);
    out[6] = (uint8_t)((h->stream_id >> 16) & 0xFFU);
    out[7] = (uint8_t)((h->stream_id >> 8) & 0xFFU);
    out[8] = (uint8_t)(h->stream_id & 0xFFU);
}

static int decode_h2(const uint8_t *in, size_t len, Http2FrameHdr *h) {
    if (len != 9) return 0;
    h->len_hi = in[0];
    h->len_lo = (uint16_t)(((uint16_t)in[1] << 8) | in[2]);
    h->frame_type = in[3];
    h->flags = in[4];
    h->stream_id = ((uint32_t)in[5] << 24) | ((uint32_t)in[6] << 16)
        | ((uint32_t)in[7] << 8) | (uint32_t)in[8];
    return 1;
}

static void run_w3_h2(uint64_t n) {
    static const uint8_t SHORT_BUF[5] = { 0, 0, 16, 1, 4 };
    Http2FrameHdr tmp;
    int err_ok = !decode_h2(SHORT_BUF, sizeof(SHORT_BUF), &tmp);

    uint64_t state = 369258147ULL;
    uint32_t fctr = 0;
    uint64_t valid = 0, total_len = 0, hash = 0;
    uint8_t wire[9];

    for (uint64_t i = 0; i < n; ++i) {
        state = (state * LCG_MUL + LCG_INC) & U31_MASK;
        Http2FrameHdr src;
        src.len_hi = (uint8_t)((state >> 18) & 3ULL);
        src.len_lo = (uint16_t)((state >> 4) & 16383ULL);
        src.frame_type = (uint8_t)(state % 10ULL);
        src.flags = (uint8_t)((state >> 8) & 61ULL);
        uint32_t base_sid = (uint32_t)((i * 2ULL + 1ULL) & U31_MASK);
        src.stream_id = (fctr == 30U) ? (base_sid | 0x80000000U) : base_sid;

        encode_h2(&src, wire);
        wire_barrier(wire);
        Http2FrameHdr dec;
        if (!decode_h2(wire, 9, &dec)) {
            memset(&dec, 0, sizeof(dec));
            dec.stream_id = 0x80000000U;
        }
        uint64_t dec_len = ((uint64_t)dec.len_hi << 16) | (uint64_t)dec.len_lo;
        if (dec.stream_id < 0x80000000U) ++valid;
        total_len += dec_len;
        uint64_t mix = dec_len + (uint64_t)dec.frame_type * 13ULL
            + (uint64_t)dec.flags + ((uint64_t)dec.stream_id % 10007ULL);
        hash = (hash * HASH_MUL + mix) % HASH_MOD;
        fctr = (fctr < 30U) ? (fctr + 1U) : 0U;
    }
    printf(
        "w3_h2 n=%llu valid=%llu bytes=%llu err_ok=%d hash=%llu\n",
        (unsigned long long)n, (unsigned long long)valid,
        (unsigned long long)total_len, err_ok, (unsigned long long)hash
    );
}

/* --- Workload 4: ZIP 46-Byte Central-Directory Header (PKWARE APPNOTE 4.3.12) --- */

typedef struct {
    uint32_t sig, crc32, comp_size, uncomp_size, ext_attr, local_hdr_off;
    uint16_t ver_made, ver_need, flags, method, mod_time, mod_date;
    uint16_t name_len, extra_len, comment_len, disk_start, int_attr;
} ZipCdHdr;

static void put_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)(v >> 8);
}

static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)(v >> 24);
}

static uint16_t get_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
        | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void encode_zip_cd(const ZipCdHdr *h, uint8_t out[46]) {
    put_le32(out + 0, h->sig);
    put_le16(out + 4, h->ver_made);
    put_le16(out + 6, h->ver_need);
    put_le16(out + 8, h->flags);
    put_le16(out + 10, h->method);
    put_le16(out + 12, h->mod_time);
    put_le16(out + 14, h->mod_date);
    put_le32(out + 16, h->crc32);
    put_le32(out + 20, h->comp_size);
    put_le32(out + 24, h->uncomp_size);
    put_le16(out + 28, h->name_len);
    put_le16(out + 30, h->extra_len);
    put_le16(out + 32, h->comment_len);
    put_le16(out + 34, h->disk_start);
    put_le16(out + 36, h->int_attr);
    put_le32(out + 38, h->ext_attr);
    put_le32(out + 42, h->local_hdr_off);
}

static int decode_zip_cd(const uint8_t *in, size_t len, ZipCdHdr *h) {
    if (len != 46) return 0;
    h->sig = get_le32(in + 0);
    h->ver_made = get_le16(in + 4);
    h->ver_need = get_le16(in + 6);
    h->flags = get_le16(in + 8);
    h->method = get_le16(in + 10);
    h->mod_time = get_le16(in + 12);
    h->mod_date = get_le16(in + 14);
    h->crc32 = get_le32(in + 16);
    h->comp_size = get_le32(in + 20);
    h->uncomp_size = get_le32(in + 24);
    h->name_len = get_le16(in + 28);
    h->extra_len = get_le16(in + 30);
    h->comment_len = get_le16(in + 32);
    h->disk_start = get_le16(in + 34);
    h->int_attr = get_le16(in + 36);
    h->ext_attr = get_le32(in + 38);
    h->local_hdr_off = get_le32(in + 42);
    return 1;
}

static void run_w4_zip(uint64_t n) {
    static const uint8_t SHORT_ZIP[12] = {
        0x50, 0x4B, 0x01, 0x02, 20, 0, 20, 0, 0, 0, 8, 0
    };
    ZipCdHdr tmp;
    int err_ok = !decode_zip_cd(SHORT_ZIP, sizeof(SHORT_ZIP), &tmp);

    uint64_t state = 481516234ULL;
    uint32_t fctr = 0;
    uint64_t valid = 0, sum_comp = 0, sum_uncomp = 0, hash = 0;
    uint8_t wire[46];

    for (uint64_t i = 0; i < n; ++i) {
        state = (state * LCG_MUL + LCG_INC) & U31_MASK;
        uint16_t meth = ((state & 3ULL) == 0ULL) ? 0U : 8U;
        uint32_t uncomp = (uint32_t)(((state >> 2) & 65535ULL) + 64ULL);
        uint32_t comp = (meth == 0U) ? uncomp : (uint32_t)((uncomp * 5ULL) / 8ULL);
        ZipCdHdr src = {
            .sig = (fctr == 28U) ? 0x02014B51U : 0x02014B50U,
            .ver_made = 20U, .ver_need = 20U, .flags = 0U, .method = meth,
            .mod_time = 0x4821U, .mod_date = 0x5992U,
            .crc32 = (uint32_t)(state ^ 0x5A3C1E0FULL),
            .comp_size = comp, .uncomp_size = uncomp,
            .name_len = (uint16_t)(((state >> 10) & 31ULL) + 4ULL),
            .extra_len = 0U, .comment_len = 0U, .disk_start = 0U, .int_attr = 0U,
            .ext_attr = 0x81A40000U,
            .local_hdr_off = (uint32_t)((i * 128ULL) & U31_MASK),
        };
        encode_zip_cd(&src, wire);
        wire_barrier(wire);
        ZipCdHdr dec;
        if (!decode_zip_cd(wire, 46, &dec)) memset(&dec, 0, sizeof(dec));
        if (dec.sig == 0x02014B50U) ++valid;
        sum_comp += dec.comp_size;
        sum_uncomp += dec.uncomp_size;
        uint64_t mix = ((uint64_t)dec.crc32 % 10007ULL)
            + (uint64_t)dec.comp_size + (uint64_t)dec.name_len + (uint64_t)dec.method;
        hash = (hash * HASH_MUL + mix) % HASH_MOD;
        fctr = (fctr < 28U) ? (fctr + 1U) : 0U;
    }
    printf(
        "w4_zip n=%llu valid=%llu comp=%llu uncomp=%llu err_ok=%d hash=%llu\n",
        (unsigned long long)n, (unsigned long long)valid,
        (unsigned long long)sum_comp, (unsigned long long)sum_uncomp,
        err_ok, (unsigned long long)hash
    );
}

int main(int argc, char **argv) {
    const char *mode = (argc >= 2) ? argv[1] : "all";
    const char *arg2 = (argc >= 3) ? argv[2] : "";
    if (strcmp(mode, "--test") == 0) {
        run_w1_json(128);
        run_w2_csv(128);
        run_w3_h2(128);
        run_w4_zip(128);
    } else if (strcmp(mode, "w1") == 0) {
        run_w1_json(parse_u64_arg(arg2, 16384));
    } else if (strcmp(mode, "w2") == 0) {
        run_w2_csv(parse_u64_arg(arg2, 16384));
    } else if (strcmp(mode, "w3") == 0) {
        run_w3_h2(parse_u64_arg(arg2, 65536));
    } else if (strcmp(mode, "w4") == 0) {
        run_w4_zip(parse_u64_arg(arg2, 32768));
    } else {
        run_w1_json(16384);
        run_w2_csv(16384);
        run_w3_h2(65536);
        run_w4_zip(32768);
    }
    return 0;
}
