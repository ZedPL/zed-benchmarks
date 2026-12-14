/*
 * Idiomatic C11 HttpArena multi-protocol benchmark baseline (15 categories + live TCP server).
 * Compiles with: gcc -O3 -march=native -flto -std=c11 -Wall -Wextra -Werror
 * Zero external dependencies; exact RFC byte-level wire parity with the pure-Zed net stack.
 */

#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <ctype.h>
#include <inttypes.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* --------------------------------------------------------------------------
 * Dynamic byte buffer & FNV-1a 64-bit response checksum accumulator
 * -------------------------------------------------------------------------- */

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} Buf;

static void buf_init(Buf *b, size_t cap) {
    b->len = 0;
    b->cap = cap ? cap : 64;
    b->data = (uint8_t *)malloc(b->cap);
    if (!b->data) abort();
}

static void buf_free(Buf *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static void buf_reserve(Buf *b, size_t add) {
    if (b->len + add <= b->cap) return;
    size_t nc = b->cap ? b->cap : 64;
    while (nc < b->len + add) nc *= 2;
    uint8_t *p = (uint8_t *)realloc(b->data, nc);
    if (!p) abort();
    b->data = p;
    b->cap = nc;
}

static inline void buf_push(Buf *b, uint8_t v) {
    if (b->len >= b->cap) buf_reserve(b, 1);
    b->data[b->len++] = v;
}

static inline void buf_append(Buf *b, const uint8_t *src, size_t n) {
    if (n == 0) return;
    buf_reserve(b, n);
    memcpy(b->data + b->len, src, n);
    b->len += n;
}

static inline void buf_append_str(Buf *b, const char *s) {
    buf_append(b, (const uint8_t *)s, strlen(s));
}

static void buf_append_uint(Buf *b, uint64_t v) {
    char tmp[32];
    int n = 0;
    if (v == 0) {
        buf_push(b, '0');
        return;
    }
    while (v > 0) {
        tmp[n++] = (char)('0' + (v % 10));
        v /= 10;
    }
    buf_reserve(b, (size_t)n);
    for (int i = n - 1; i >= 0; i--) b->data[b->len++] = (uint8_t)tmp[i];
}

static void buf_append_int(Buf *b, int64_t v) {
    if (v < 0) {
        buf_push(b, '-');
        buf_append_uint(b, (uint64_t)(-v));
    } else {
        buf_append_uint(b, (uint64_t)v);
    }
}

static void buf_push_u32le(Buf *b, uint32_t v) {
    uint8_t d[4] = {(uint8_t)(v & 0xFF), (uint8_t)((v >> 8) & 0xFF),
                    (uint8_t)((v >> 16) & 0xFF), (uint8_t)((v >> 24) & 0xFF)};
    buf_append(b, d, 4);
}

static void buf_push_u32be(Buf *b, uint32_t v) {
    uint8_t d[4] = {(uint8_t)((v >> 24) & 0xFF), (uint8_t)((v >> 16) & 0xFF),
                    (uint8_t)((v >> 8) & 0xFF), (uint8_t)(v & 0xFF)};
    buf_append(b, d, 4);
}

typedef struct {
    uint64_t fnv;
    uint64_t bytes;
    uint64_t reqs;
} FnvAcc;

static inline void fnv_fold(FnvAcc *acc, const uint8_t *data, size_t n, uint64_t add_reqs) {
    uint64_t h = acc->fnv;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ (uint64_t)data[i]) * UINT64_C(1099511628211);
    }
    acc->fnv = h;
    acc->bytes += n;
    acc->reqs += add_reqs;
}

static uint64_t mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

/* --------------------------------------------------------------------------
 * IEEE 802.3 CRC-32, GZIP/DEFLATE, and FIPS 180-4 SHA-1 + Base64
 * -------------------------------------------------------------------------- */

static uint32_t CRC32_TBL[256];
static bool CRC32_READY = false;

static void crc32_init(void) {
    if (CRC32_READY) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int j = 0; j < 8; j++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        CRC32_TBL[i] = c;
    }
    CRC32_READY = true;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t n) {
    for (size_t i = 0; i < n; i++) crc = CRC32_TBL[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return crc;
}

static uint32_t crc32_calc(const uint8_t *data, size_t n) {
    return crc32_update(0xFFFFFFFFu, data, n) ^ 0xFFFFFFFFu;
}

static void gzip_compress_buf(Buf *out, const uint8_t *data, size_t n) {
    static const uint8_t HDR[10] = {0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 0, 0xFF};
    buf_append(out, HDR, 10);
    if (n == 0) {
        static const uint8_t EMPTY_BLK[5] = {1, 0, 0, 0xFF, 0xFF};
        buf_append(out, EMPTY_BLK, 5);
    } else {
        size_t pos = 0;
        while (pos < n) {
            size_t rem = n - pos;
            size_t take = rem <= 16384 ? rem : 16384;
            uint8_t bfinal = (pos + take >= n) ? 1 : 0;
            uint16_t blen = (uint16_t)take;
            uint16_t nlen = (uint16_t)(blen ^ 0xFFFFu);
            uint8_t bh[5] = {bfinal, (uint8_t)(blen & 0xFF), (uint8_t)(blen >> 8),
                             (uint8_t)(nlen & 0xFF), (uint8_t)(nlen >> 8)};
            buf_append(out, bh, 5);
            buf_append(out, data + pos, take);
            pos += take;
        }
    }
    buf_push_u32le(out, crc32_calc(data, n));
    buf_push_u32le(out, (uint32_t)(n & 0xFFFFFFFFu));
}

static inline uint32_t rotl32(uint32_t x, int r) { return (x << r) | (x >> (32 - r)); }

static void sha1_calc(const uint8_t *msg, size_t len, uint8_t digest[20]) {
    uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
    uint64_t bit_len = (uint64_t)len * 8;
    size_t rem = (len + 1) % 64;
    size_t zpad = (rem <= 56) ? (56 - rem) : (120 - rem);
    size_t total = len + 1 + zpad + 8;
    uint8_t stack_buf[256];
    uint8_t *pad = total <= sizeof(stack_buf) ? stack_buf : (uint8_t *)malloc(total);
    memcpy(pad, msg, len);
    pad[len] = 0x80;
    memset(pad + len + 1, 0, zpad);
    for (int i = 0; i < 8; i++) pad[len + 1 + zpad + i] = (uint8_t)((bit_len >> ((7 - i) * 8)) & 0xFF);
    for (size_t off = 0; off < total; off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {
            const uint8_t *p = pad + off + i * 4;
            w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
        }
        for (int i = 16; i < 80; i++) w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int t = 0; t < 80; t++) {
            uint32_t f, k;
            if (t < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999u; }
            else if (t < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
            else if (t < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
            uint32_t tmp = rotl32(a, 5) + f + e + k + w[t];
            e = d; d = c; c = rotl32(b, 30); b = a; a = tmp;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    if (pad != stack_buf) free(pad);
    for (int i = 0; i < 20; i++) digest[i] = (uint8_t)((h[i / 4] >> ((3 - (i % 4)) * 8)) & 0xFF);
}

static size_t base64_encode(const uint8_t *data, size_t n, uint8_t *out) {
    static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint8_t b0 = data[i];
        bool h1 = (i + 1 < n), h2 = (i + 2 < n);
        uint8_t b1 = h1 ? data[i + 1] : 0;
        uint8_t b2 = h2 ? data[i + 2] : 0;
        out[o++] = (uint8_t)B64[b0 >> 2];
        out[o++] = (uint8_t)B64[((b0 & 3) << 4) | (b1 >> 4)];
        out[o++] = h1 ? (uint8_t)B64[((b1 & 15) << 2) | (b2 >> 6)] : '=';
        out[o++] = h2 ? (uint8_t)B64[b2 & 63] : '=';
    }
    return o;
}

/* --------------------------------------------------------------------------
 * HTTP types, spans, query parsing, radix/trie router, static files, ArenaDb
 * -------------------------------------------------------------------------- */

typedef struct { size_t off, len; } Span;
typedef struct { Span name, value; } HdrSpan;

typedef struct {
    Span method, path, query;
    HdrSpan headers[64];
    int nheaders;
    bool keep_alive;
    bool chunked;
    size_t body_off, body_len, consumed;
    Buf decoded_body;
} H1Req;

typedef struct {
    char name[64];
    size_t name_len;
    char value[256];
    size_t value_len;
} HttpHdr;

typedef struct {
    int status;
    bool keep_alive;
    HttpHdr headers[8];
    int nheaders;
    Buf body;
} HttpResp;

static inline uint8_t low_b(uint8_t b) { return (b >= 'A' && b <= 'Z') ? (uint8_t)(b + 32) : b; }

static bool span_eq_str(const uint8_t *buf, Span sp, const char *s, bool ci) {
    size_t sl = strlen(s);
    if (sp.len != sl) return false;
    for (size_t i = 0; i < sl; i++) {
        uint8_t a = ci ? low_b(buf[sp.off + i]) : buf[sp.off + i];
        uint8_t b = ci ? low_b((uint8_t)s[i]) : (uint8_t)s[i];
        if (a != b) return false;
    }
    return true;
}

static bool bytes_eq_str(const uint8_t *a, size_t alen, const char *s, bool ci) {
    return span_eq_str(a, (Span){0, alen}, s, ci);
}

static bool bytes_starts_with(const uint8_t *a, size_t alen, const char *p, bool ci) {
    size_t pl = strlen(p);
    if (alen < pl) return false;
    return span_eq_str(a, (Span){0, pl}, p, ci);
}

static int hex_val(uint8_t b) {
    if (b >= '0' && b <= '9') return b - '0';
    if (b >= 'A' && b <= 'F') return b - 'A' + 10;
    if (b >= 'a' && b <= 'f') return b - 'a' + 10;
    return -1;
}

static int parse_int_span(const uint8_t *buf, size_t s, size_t e, int64_t *out) {
    while (s < e && (buf[s] == ' ' || buf[s] == '\t')) s++;
    while (e > s && (buf[e - 1] == ' ' || buf[e - 1] == '\t')) e--;
    if (s >= e) return -1;
    bool neg = false;
    if (buf[s] == '-') { neg = true; s++; }
    if (s >= e || e - s > 10) return -1;
    int64_t v = 0;
    for (size_t i = s; i < e; i++) {
        if (buf[i] < '0' || buf[i] > '9') return -1;
        v = v * 10 + (buf[i] - '0');
        if (v > 2147483647) return -1;
    }
    *out = neg ? -v : v;
    return 0;
}

static int method_id(const uint8_t *buf, Span sp) {
    if (sp.len == 3 && memcmp(buf + sp.off, "GET", 3) == 0) return 0;
    if (sp.len == 4 && memcmp(buf + sp.off, "POST", 4) == 0) return 1;
    if (sp.len == 3 && memcmp(buf + sp.off, "PUT", 3) == 0) return 2;
    if (sp.len == 6 && memcmp(buf + sp.off, "DELETE", 6) == 0) return 3;
    if (sp.len == 4 && memcmp(buf + sp.off, "HEAD", 4) == 0) return 4;
    if (sp.len == 7 && memcmp(buf + sp.off, "OPTIONS", 7) == 0) return 5;
    if (sp.len == 5 && memcmp(buf + sp.off, "PATCH", 5) == 0) return 6;
    return -1;
}

static const char *status_reason(int status) {
    switch (status) {
        case 101: return "Switching Protocols";
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 431: return "Request Header Fields Too Large";
        default: return "Unknown";
    }
}

typedef struct {
    int rows[100];
    int len;
} ArenaDb;

static void arena_db_init(ArenaDb *db, int count) {
    db->len = count;
    uint64_t seed = 2463534242ULL;
    for (int i = 0; i < count; i++) {
        seed = (seed * 1103515245ULL + 12345ULL) & 0x7FFFFFFFULL;
        db->rows[i] = (int)(seed % 10000ULL) + 1;
    }
}

static int arena_db_get(const ArenaDb *db, int id) {
    if (db->len == 0) return 0;
    int idx = (id <= 0) ? 0 : ((id - 1) % db->len);
    return db->rows[idx];
}

typedef struct {
    const char *path;
    const char *ctype;
    const char *body;
    size_t body_len;
    char etag[32];
} StaticFile;

static StaticFile STATIC_FILES[4];

static void static_files_init(void) {
    const char *paths[4] = {"/index.html", "/app.js", "/style.css", "/data.json"};
    const char *cts[4] = {"text/html; charset=utf-8", "application/javascript; charset=utf-8",
                          "text/css; charset=utf-8", "application/json"};
    const char *bodies[4] = {"<!doctype html><h1>Zed HttpArena</h1>", "export const ok = true;",
                             "body{margin:0}", "{\"arena\":\"zed\"}"};
    for (int i = 0; i < 4; i++) {
        STATIC_FILES[i].path = paths[i];
        STATIC_FILES[i].ctype = cts[i];
        STATIC_FILES[i].body = bodies[i];
        STATIC_FILES[i].body_len = strlen(bodies[i]);
        uint32_t crc = crc32_calc((const uint8_t *)bodies[i], STATIC_FILES[i].body_len);
        snprintf(STATIC_FILES[i].etag, sizeof(STATIC_FILES[i].etag), "\"%08x-%zx\"",
                 crc, STATIC_FILES[i].body_len);
    }
}

/* Flat-arena deterministic radix/trie router mirroring zed/lib/net/router.zed */
typedef struct {
    char seg[32];
    size_t seg_len;
    int handlers[8];
    int first_child;
    int next_sibling;
    int param_child;
    int wild_child;
} RouteNode;

typedef struct {
    RouteNode nodes[32];
    int nnodes;
} Router;

static void router_init(Router *r) {
    memset(r, 0, sizeof(*r));
    r->nnodes = 1;
    for (int i = 0; i < 8; i++) r->nodes[0].handlers[i] = -1;
    r->nodes[0].first_child = r->nodes[0].next_sibling = r->nodes[0].param_child = r->nodes[0].wild_child = -1;
}

static int router_new_node(Router *r, const char *seg, size_t len) {
    int id = r->nnodes++;
    RouteNode *nd = &r->nodes[id];
    nd->seg_len = len;
    if (len) memcpy(nd->seg, seg, len);
    for (int i = 0; i < 8; i++) nd->handlers[i] = -1;
    nd->first_child = nd->next_sibling = nd->param_child = nd->wild_child = -1;
    return id;
}

static int router_find_child(const Router *r, int nid, const uint8_t *seg, size_t len) {
    for (int cur = r->nodes[nid].first_child; cur >= 0; cur = r->nodes[cur].next_sibling) {
        if (r->nodes[cur].seg_len == len && memcmp(r->nodes[cur].seg, seg, len) == 0) return cur;
    }
    return -1;
}

static void router_add(Router *r, int mid, const char *pat, int hid) {
    size_t pos = 0, n = strlen(pat);
    int cur = 0;
    while (pos < n) {
        while (pos < n && pat[pos] == '/') pos++;
        size_t s = pos;
        while (pos < n && pat[pos] != '/') pos++;
        if (pos == s) break;
        size_t sl = pos - s;
        if (pat[s] == '*') {
            if (r->nodes[cur].wild_child < 0) r->nodes[cur].wild_child = router_new_node(r, pat + s + 1, sl - 1);
            cur = r->nodes[cur].wild_child;
        } else if (pat[s] == ':') {
            if (r->nodes[cur].param_child < 0) r->nodes[cur].param_child = router_new_node(r, pat + s + 1, sl - 1);
            cur = r->nodes[cur].param_child;
        } else {
            int hit = router_find_child(r, cur, (const uint8_t *)(pat + s), sl);
            if (hit >= 0) cur = hit;
            else {
                int nid = router_new_node(r, pat + s, sl);
                r->nodes[nid].next_sibling = r->nodes[cur].first_child;
                r->nodes[cur].first_child = nid;
                cur = nid;
            }
        }
    }
    r->nodes[cur].handlers[mid] = hid;
}

typedef struct {
    int handler_id;
    Span param;
    Span params[4];
    int nparams;
    Span wildcard;
} RouteMatch;

static int router_match(const Router *r, int mid, const uint8_t *path, size_t plen, RouteMatch *out) {
    out->handler_id = -1;
    out->param = (Span){0, 0};
    out->nparams = 0;
    out->wildcard = (Span){0, 0};
    size_t pos = 0;
    int cur = 0;
    while (pos < plen) {
        while (pos < plen && path[pos] == '/') pos++;
        size_t s = pos;
        while (pos < plen && path[pos] != '/') pos++;
        if (pos == s) break;
        size_t sl = pos - s;
        int hit = router_find_child(r, cur, path + s, sl);
        if (hit >= 0) cur = hit;
        else if (r->nodes[cur].param_child >= 0) {
            out->param = (Span){s, sl};
            if (out->nparams < 4) out->params[out->nparams++] = (Span){s, sl};
            cur = r->nodes[cur].param_child;
        } else if (r->nodes[cur].wild_child >= 0) {
            out->wildcard = (Span){s, plen - s};
            cur = r->nodes[cur].wild_child;
            break;
        } else return 404;
    }
    int hid = r->nodes[cur].handlers[mid];
    if (hid >= 0) { out->handler_id = hid; return 0; }
    for (int k = 0; k < 8; k++) if (r->nodes[cur].handlers[k] >= 0) return 405;
    return 404;
}

static void arena_router_init(Router *r) {
    router_init(r);
    router_add(r, 0, "/baseline11", 1);
    router_add(r, 1, "/baseline11", 1);
    router_add(r, 0, "/json", 2);
    router_add(r, 1, "/upload", 3);
    router_add(r, 0, "/static/*path", 4);
    router_add(r, 0, "/db", 5);
    router_add(r, 0, "/db/:id", 5);
    router_add(r, 0, "/queries", 6);
    router_add(r, 0, "/updates", 7);
    router_add(r, 0, "/users/:id/posts/:post_id", 8);
    router_add(r, 0, "/headers", 9);
}

/* --------------------------------------------------------------------------
 * HTTP/1.1 parser, chunked, multipart, endpoint dispatcher, serializer
 * -------------------------------------------------------------------------- */

static int find_crlf(const uint8_t *raw, size_t n, size_t pos, size_t max_end) {
    size_t lim = max_end < n ? max_end : n;
    for (size_t i = pos; i < lim; i++) {
        if (raw[i] == '\r') {
            if (i + 1 < n && raw[i + 1] == '\n') return (int)i;
            return (i + 1 >= n) ? -1 : -2;
        }
        if (raw[i] == '\n') return -2;
    }
    return (lim < n && max_end < n) ? -3 : -1;
}

static int h1_decode_chunked(const uint8_t *raw, size_t n, size_t off, Buf *out, size_t *consumed) {
    size_t pos = off;
    out->len = 0;
    for (;;) {
        int cr = find_crlf(raw, n, pos, n);
        if (cr <= (int)pos) return -1;
        size_t semi = (size_t)cr;
        for (size_t p = pos; p < (size_t)cr; p++) if (raw[p] == ';') { semi = p; break; }
        while (semi > pos && (raw[semi - 1] == ' ' || raw[semi - 1] == '\t')) semi--;
        if (semi == pos || semi - pos > 7) return -1;
        size_t sz = 0;
        for (size_t p = pos; p < semi; p++) {
            int d = hex_val(raw[p]);
            if (d < 0) return -1;
            sz = sz * 16 + (size_t)d;
        }
        size_t ds = (size_t)cr + 2;
        if (sz == 0) {
            size_t tp = ds;
            for (;;) {
                int tl = find_crlf(raw, n, tp, n);
                if (tl < 0) return -1;
                if ((size_t)tl == tp) { *consumed = (size_t)tl + 2; return 0; }
                tp = (size_t)tl + 2;
            }
        }
        if (ds + sz + 2 > n || raw[ds + sz] != '\r' || raw[ds + sz + 1] != '\n') return -1;
        buf_append(out, raw + ds, sz);
        pos = ds + sz + 2;
    }
}

static int h1_parse_request(const uint8_t *raw, size_t n, size_t start, H1Req *req) {
    int rl_end = find_crlf(raw, n, start, start + 8192);
    if (rl_end <= (int)start) return -1;
    size_t sp1 = 0, sp2 = 0;
    for (size_t p = start; p < (size_t)rl_end; p++) {
        if (raw[p] == ' ') {
            if (!sp1) sp1 = p;
            else if (!sp2) sp2 = p;
            else return -1;
        }
    }
    if (!sp1 || !sp2) return -1;
    bool is11 = span_eq_str(raw, (Span){sp2 + 1, (size_t)rl_end - sp2 - 1}, "HTTP/1.1", false);
    bool is10 = span_eq_str(raw, (Span){sp2 + 1, (size_t)rl_end - sp2 - 1}, "HTTP/1.0", false);
    if (!is11 && !is10) return -1;
    req->method = (Span){start, sp1 - start};
    size_t toff = sp1 + 1, tlen = sp2 - toff;
    size_t qpos = tlen;
    for (size_t i = 0; i < tlen; i++) if (raw[toff + i] == '?') { qpos = i; break; }
    req->path = (Span){toff, qpos};
    req->query = (qpos < tlen) ? (Span){toff + qpos + 1, tlen - qpos - 1} : (Span){toff + tlen, 0};
    req->nheaders = 0;
    req->keep_alive = is11;
    req->chunked = false;
    bool has_cl = false, has_te = false;
    int64_t cl_val = 0;
    int host_cnt = 0;
    size_t pos = (size_t)rl_end + 2;
    for (;;) {
        int le = find_crlf(raw, n, pos, pos + 16384);
        if (le < 0) return -1;
        if ((size_t)le == pos) { pos = (size_t)le + 2; break; }
        if (req->nheaders >= 64) return -1;
        size_t col = pos;
        while (col < (size_t)le && raw[col] != ':') col++;
        if (col >= (size_t)le) return -1;
        size_t vs = col + 1, ve = (size_t)le;
        while (vs < ve && (raw[vs] == ' ' || raw[vs] == '\t')) vs++;
        while (ve > vs && (raw[ve - 1] == ' ' || raw[ve - 1] == '\t')) ve--;
        Span nsp = {pos, col - pos}, vsp = {vs, ve - vs};
        req->headers[req->nheaders++] = (HdrSpan){nsp, vsp};
        if (span_eq_str(raw, nsp, "host", true)) host_cnt++;
        else if (span_eq_str(raw, nsp, "content-length", true)) {
            if (has_cl || has_te || parse_int_span(raw, vs, ve, &cl_val) < 0 || cl_val < 0) return -1;
            has_cl = true;
        } else if (span_eq_str(raw, nsp, "transfer-encoding", true)) {
            if (has_cl || has_te || !span_eq_str(raw, vsp, "chunked", true)) return -1;
            has_te = true;
        } else if (span_eq_str(raw, nsp, "connection", true)) {
            if (span_eq_str(raw, vsp, "close", true)) req->keep_alive = false;
            else if (span_eq_str(raw, vsp, "keep-alive", true)) req->keep_alive = true;
        }
        pos = (size_t)le + 2;
    }
    if (is11 && host_cnt != 1) return -1;
    req->body_off = pos;
    if (has_te) {
        req->chunked = true;
        if (h1_decode_chunked(raw, n, pos, &req->decoded_body, &req->consumed) < 0) return -1;
        req->body_len = req->decoded_body.len;
    } else if (has_cl) {
        if (pos + (size_t)cl_val > n) return -1;
        req->body_len = (size_t)cl_val;
        req->consumed = pos + (size_t)cl_val;
    } else {
        req->body_len = 0;
        req->consumed = pos;
    }
    return 0;
}

static bool h1_find_header(const uint8_t *raw, const H1Req *req, const char *name, Span *out) {
    for (int i = 0; i < req->nheaders; i++) {
        if (span_eq_str(raw, req->headers[i].name, name, true)) { *out = req->headers[i].value; return true; }
    }
    return false;
}

static void resp_add_hdr(HttpResp *r, const char *name, const char *val, size_t vlen) {
    HttpHdr *h = &r->headers[r->nheaders++];
    h->name_len = strlen(name);
    memcpy(h->name, name, h->name_len);
    h->value_len = vlen;
    memcpy(h->value, val, vlen);
}

static void resp_set(HttpResp *r, int status, bool keep_alive, const char *ctype) {
    r->status = status;
    r->keep_alive = keep_alive;
    r->nheaders = 0;
    r->body.len = 0;
    resp_add_hdr(r, "content-type", ctype, strlen(ctype));
}

static void h1_serialize(const HttpResp *resp, Buf *out) {
    buf_append_str(out, "HTTP/1.1 ");
    buf_append_uint(out, (uint64_t)resp->status);
    buf_push(out, ' ');
    buf_append_str(out, status_reason(resp->status));
    buf_append_str(out, "\r\nConnection: ");
    buf_append_str(out, resp->keep_alive ? "keep-alive\r\n" : "close\r\n");
    buf_append_str(out, "Content-Length: ");
    buf_append_uint(out, resp->body.len);
    buf_append_str(out, "\r\n");
    for (int i = 0; i < resp->nheaders; i++) {
        buf_append(out, (const uint8_t *)resp->headers[i].name, resp->headers[i].name_len);
        buf_append_str(out, ": ");
        buf_append(out, (const uint8_t *)resp->headers[i].value, resp->headers[i].value_len);
        buf_append_str(out, "\r\n");
    }
    buf_append_str(out, "\r\n");
    buf_append(out, resp->body.data, resp->body.len);
}

static const uint8_t *find_bytes(const uint8_t *hay, size_t hlen, const uint8_t *ndl, size_t nlen) {
    if (nlen == 0 || hlen < nlen) return NULL;
    for (size_t i = 0; i + nlen <= hlen; i++) {
        if (hay[i] == ndl[0] && memcmp(hay + i, ndl, nlen) == 0) return hay + i;
    }
    return NULL;
}

static void json_append_db_row(Buf *b, int id, int rnd) {
    buf_append_str(b, "{\"id\":");
    buf_append_int(b, id);
    buf_append_str(b, ",\"randomNumber\":");
    buf_append_int(b, rnd);
    buf_push(b, '}');
}

static void handle_upload(const uint8_t *ct, size_t ct_len, const uint8_t *body, size_t blen,
                          bool ka, HttpResp *resp) {
    uint64_t total_bytes = 0, byte_sum = 0;
    uint32_t crc = 0xFFFFFFFFu;
    int part_count = 0;
    if (ct_len > 0 && bytes_starts_with(ct, ct_len, "multipart/form-data", true)) {
        const uint8_t *bp = find_bytes(ct, ct_len, (const uint8_t *)"boundary=", 9);
        if (!bp) { resp_set(resp, 400, ka, "text/plain; charset=utf-8"); buf_append_str(&resp->body, "upload rejected"); return; }
        const uint8_t *bs = bp + 9;
        const uint8_t *be = ct + ct_len;
        bool quoted = (bs < be && *bs == '"');
        if (quoted) bs++;
        const uint8_t *p = bs;
        while (p < be && (quoted ? (*p != '"') : (*p != ';' && *p != ' ' && *p != '\t'))) p++;
        uint8_t delim[80];
        size_t dlen = (size_t)(p - bs) + 2;
        delim[0] = '-'; delim[1] = '-';
        memcpy(delim + 2, bs, (size_t)(p - bs));
        const uint8_t *cur = find_bytes(body, blen, delim, dlen);
        if (!cur) { resp_set(resp, 400, ka, "text/plain; charset=utf-8"); buf_append_str(&resp->body, "upload rejected"); return; }
        size_t pos = (size_t)(cur - body) + dlen;
        while (pos + 2 <= blen) {
            if (body[pos] == '-' && body[pos + 1] == '-') break;
            if (body[pos] != '\r' || body[pos + 1] != '\n') break;
            pos += 2;
            const uint8_t *hend = find_bytes(body + pos, blen - pos, (const uint8_t *)"\r\n\r\n", 4);
            if (!hend) break;
            size_t pstart = (size_t)(hend - body) + 4;
            const uint8_t *nxt = find_bytes(body + pstart, blen - pstart, delim, dlen);
            if (!nxt || (size_t)(nxt - body) < pstart + 2) break;
            size_t plen = (size_t)(nxt - body) - 2 - pstart;
            for (size_t j = 0; j < plen; j++) byte_sum += body[pstart + j];
            crc = crc32_update(crc, body + pstart, plen);
            total_bytes += plen;
            part_count++;
            pos = (size_t)(nxt - body) + dlen;
        }
    } else {
        for (size_t i = 0; i < blen; i++) byte_sum += body[i];
        crc = crc32_update(crc, body, blen);
        total_bytes = blen;
        part_count = 1;
    }
    crc ^= 0xFFFFFFFFu;
    resp_set(resp, 200, ka, "application/json");
    buf_append_str(&resp->body, "{\"bytes\":");
    buf_append_uint(&resp->body, total_bytes);
    buf_append_str(&resp->body, ",\"sum\":");
    buf_append_uint(&resp->body, byte_sum);
    buf_append_str(&resp->body, ",\"crc32\":");
    buf_append_uint(&resp->body, crc);
    buf_append_str(&resp->body, ",\"parts\":");
    buf_append_int(&resp->body, part_count);
    buf_push(&resp->body, '}');
}

static void dispatch_core(const Router *r, ArenaDb *db, int mid, const uint8_t *path, size_t plen,
                          const uint8_t *query, size_t qlen, const uint8_t *body, size_t blen,
                          bool ka, HttpResp *resp) {
    RouteMatch rm;
    int err = router_match(r, mid, path, plen, &rm);
    if (err != 0) {
        resp_set(resp, err, ka, "text/plain; charset=utf-8");
        buf_append_str(&resp->body, err == 405 ? "method not allowed" : "not found");
        return;
    }
    if (rm.handler_id == 1) {
        int64_t sum = 0; int cnt = 0;
        size_t pos = 0;
        while (pos < qlen) {
            size_t se = pos;
            while (se < qlen && query[se] != '&') se++;
            size_t eq = pos;
            while (eq < se && query[eq] != '=') eq++;
            if (eq < se) {
                int64_t v = 0;
                if (parse_int_span(query, eq + 1, se, &v) == 0) { sum += v; cnt++; }
            }
            pos = se + 1;
        }
        resp_set(resp, 200, ka, "text/plain; charset=utf-8");
        if (cnt > 0 && blen > 0) {
            buf_append_str(&resp->body, "sum="); buf_append_int(&resp->body, sum);
            buf_push(&resp->body, ':'); buf_append(&resp->body, body, blen);
        } else if (cnt > 0) {
            buf_append_str(&resp->body, "sum="); buf_append_int(&resp->body, sum);
        } else if (blen > 0) {
            buf_append(&resp->body, body, blen);
        } else {
            buf_append_str(&resp->body, "Hello, World!");
        }
    } else if (rm.handler_id == 2) {
        resp_set(resp, 200, ka, "application/json");
        buf_append_str(&resp->body, "{\"message\":\"Hello, World!\"}");
    } else if (rm.handler_id == 5 || rm.handler_id == 6 || rm.handler_id == 7) {
        int64_t id = 1, cnt = 1;
        if (rm.param.len > 0) parse_int_span(path, rm.param.off, rm.param.off + rm.param.len, &id);
        size_t pos = 0;
        while (pos < qlen) {
            size_t se = pos;
            while (se < qlen && query[se] != '&') se++;
            size_t eq = pos;
            while (eq < se && query[eq] != '=') eq++;
            if (eq < se) {
                if (bytes_eq_str(query + pos, eq - pos, "id", false))
                    parse_int_span(query, eq + 1, se, &id);
                else if (bytes_eq_str(query + pos, eq - pos, "queries", false)) {
                    if (parse_int_span(query, eq + 1, se, &cnt) < 0) cnt = 1;
                }
            }
            pos = se + 1;
        }
        resp_set(resp, 200, ka, "application/json");
        if (rm.handler_id == 5) {
            int rid = (id < 1) ? 1 : (int)id;
            json_append_db_row(&resp->body, rid, arena_db_get(db, rid));
        } else {
            int qn = (cnt < 1) ? 1 : (cnt > 500 ? 500 : (int)cnt);
            buf_push(&resp->body, '[');
            for (int i = 0; i < qn; i++) {
                int rid = (int)((id + i - 1) % db->len) + 1;
                int val;
                if (rm.handler_id == 7) {
                    int old = arena_db_get(db, rid);
                    val = (int)((((uint64_t)old * 1103515245ULL + 12345ULL) & 0x7FFFFFFFULL) % 10000ULL) + 1;
                    db->rows[rid - 1] = val;
                } else {
                    val = arena_db_get(db, rid);
                }
                if (i > 0) buf_push(&resp->body, ',');
                json_append_db_row(&resp->body, rid, val);
            }
            buf_push(&resp->body, ']');
        }
    } else if (rm.handler_id == 8) {
        int64_t uid = 0, pid = 0;
        if (rm.nparams > 0) parse_int_span(path, rm.params[0].off, rm.params[0].off + rm.params[0].len, &uid);
        if (rm.nparams > 1) parse_int_span(path, rm.params[1].off, rm.params[1].off + rm.params[1].len, &pid);
        resp_set(resp, 200, ka, "application/json");
        buf_append_str(&resp->body, "{\"user\":");
        buf_append_int(&resp->body, uid);
        buf_append_str(&resp->body, ",\"post\":");
        buf_append_int(&resp->body, pid);
        buf_push(&resp->body, '}');
    }
}

static void buf_append_json_escaped(Buf *b, const uint8_t *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        uint8_t c = s[i];
        if (c == '"' || c == '\\') { buf_push(b, '\\'); buf_push(b, c); }
        else if (c == '\n') { buf_append_str(b, "\\n"); }
        else if (c == '\r') { buf_append_str(b, "\\r"); }
        else if (c == '\t') { buf_append_str(b, "\\t"); }
        else if (c >= 32) { buf_push(b, c); }
    }
}

static void handle_headers_req(const uint8_t *wire, const H1Req *req, HttpResp *resp) {
    Span rid = {0, 0}, tok = {0, 0}, ck = {0, 0}, ua = {0, 0};
    bool has_rid = h1_find_header(wire, req, "x-request-id", &rid);
    bool has_tok = h1_find_header(wire, req, "x-arena-token", &tok);
    bool has_ck = h1_find_header(wire, req, "cookie", &ck);
    bool has_ua = h1_find_header(wire, req, "user-agent", &ua);
    resp_set(resp, 200, req->keep_alive, "application/json");
    if (has_rid && rid.len > 0) resp_add_hdr(resp, "x-arena-echo", (const char *)(wire + rid.off), rid.len);
    else resp_add_hdr(resp, "x-arena-echo", "none", 4);
    char cnt_buf[32];
    int cnt_len = snprintf(cnt_buf, sizeof(cnt_buf), "%d", req->nheaders);
    resp_add_hdr(resp, "x-header-count", cnt_buf, (size_t)cnt_len);
    buf_append_str(&resp->body, "{\"count\":");
    buf_append_uint(&resp->body, (uint64_t)req->nheaders);
    buf_append_str(&resp->body, ",\"request_id\":\"");
    if (has_rid) buf_append_json_escaped(&resp->body, wire + rid.off, rid.len);
    buf_append_str(&resp->body, "\",\"token\":\"");
    if (has_tok) buf_append_json_escaped(&resp->body, wire + tok.off, tok.len);
    buf_append_str(&resp->body, "\",\"cookie\":\"");
    if (has_ck) buf_append_json_escaped(&resp->body, wire + ck.off, ck.len);
    buf_append_str(&resp->body, "\",\"user_agent\":\"");
    if (has_ua) buf_append_json_escaped(&resp->body, wire + ua.off, ua.len);
    buf_append_str(&resp->body, "\"}");
}

static bool handle_http1_wire(const Router *r, ArenaDb *db, const uint8_t *wire, size_t wlen,
                              Buf *out, H1Req *req, HttpResp *resp, Buf *gz_tmp) {
    out->len = 0;
    size_t pos = 0;
    bool keep_alive = true;
    while (pos < wlen) {
        if (h1_parse_request(wire, wlen, pos, req) < 0) {
            resp_set(resp, 400, false, "text/plain; charset=utf-8");
            buf_append_str(&resp->body, "request rejected");
            h1_serialize(resp, out);
            return false;
        }
        pos = req->consumed;
        keep_alive = req->keep_alive;
        int mid = method_id(wire, req->method);
        const uint8_t *path = wire + req->path.off;
        size_t plen = req->path.len;
        const uint8_t *query = wire + req->query.off;
        size_t qlen = req->query.len;
        const uint8_t *body = req->chunked ? req->decoded_body.data : (wire + req->body_off);
        size_t blen = req->body_len;
        RouteMatch rm;
        int err = (mid >= 0) ? router_match(r, mid, path, plen, &rm) : 405;
        if (err != 0) {
            resp_set(resp, err, req->keep_alive, "text/plain; charset=utf-8");
            buf_append_str(&resp->body, err == 405 ? "method not allowed" : "not found");
        } else if (rm.handler_id == 9) {
            handle_headers_req(wire, req, resp);
        } else if (rm.handler_id == 3) {
            Span ct = {0, 0};
            bool has_ct = h1_find_header(wire, req, "content-type", &ct);
            handle_upload(has_ct ? wire + ct.off : NULL, has_ct ? ct.len : 0, body, blen, req->keep_alive, resp);
        } else if (rm.handler_id == 4) {
            Span inm = {0, 0};
            bool has_inm = h1_find_header(wire, req, "if-none-match", &inm);
            bool bad_rel = false;
            for (size_t k = 0; k < rm.wildcard.len; k++) {
                uint8_t ch = path[rm.wildcard.off + k];
                if (ch == '\\' || ch == 0 || (ch == '.' && k + 1 < rm.wildcard.len && path[rm.wildcard.off + k + 1] == '.')) {
                    bad_rel = true;
                    break;
                }
            }
            if (bad_rel) {
                resp_set(resp, 403, req->keep_alive, "text/plain; charset=utf-8");
                buf_append_str(&resp->body, "forbidden");
            } else {
                char clean[128];
                clean[0] = '/';
                size_t cl = rm.wildcard.len < 126 ? rm.wildcard.len : 126;
                memcpy(clean + 1, path + rm.wildcard.off, cl);
                clean[cl + 1] = '\0';
                int hit = -1;
                for (int k = 0; k < 4; k++) if (strcmp(STATIC_FILES[k].path, clean) == 0) { hit = k; break; }
                if (hit < 0) {
                    resp_set(resp, 404, req->keep_alive, "text/plain; charset=utf-8");
                    buf_append_str(&resp->body, "not found");
                } else {
                    const StaticFile *sf = &STATIC_FILES[hit];
                    bool matched = has_inm && span_eq_str(wire, inm, sf->etag, false);
                    resp_set(resp, matched ? 304 : 200, req->keep_alive, sf->ctype);
                    resp_add_hdr(resp, "etag", sf->etag, strlen(sf->etag));
                    resp_add_hdr(resp, "cache-control", "public, max-age=3600", 20);
                    if (!matched) buf_append(&resp->body, (const uint8_t *)sf->body, sf->body_len);
                }
            }
        } else {
            dispatch_core(r, db, mid, path, plen, query, qlen, body, blen, req->keep_alive, resp);
        }
        Span ae = {0, 0};
        if (resp->status == 200 && resp->body.len > 0 && h1_find_header(wire, req, "accept-encoding", &ae)) {
            uint8_t low[128];
            size_t al = ae.len < sizeof(low) ? ae.len : sizeof(low);
            for (size_t j = 0; j < al; j++) low[j] = low_b(wire[ae.off + j]);
            if (find_bytes(low, al, (const uint8_t *)"gzip", 4)) {
                gz_tmp->len = 0;
                gzip_compress_buf(gz_tmp, resp->body.data, resp->body.len);
                resp->body.len = 0;
                buf_append(&resp->body, gz_tmp->data, gz_tmp->len);
                resp_add_hdr(resp, "content-encoding", "gzip", 4);
                resp_add_hdr(resp, "vary", "Accept-Encoding", 15);
            }
        }
        h1_serialize(resp, out);
    }
    return keep_alive;
}

/* --------------------------------------------------------------------------
 * RFC 7541 HPACK (Huffman + static + dynamic) & RFC 9113 HTTP/2
 * -------------------------------------------------------------------------- */

static const uint8_t HUFF_LENS[256] = {
    13,23,28,28,28,28,28,28,28,24,30,28,28,30,28,28,
    28,28,28,28,28,28,30,28,28,28,28,28,28,28,28,28,
    6,10,10,12,13,6,8,11,10,10,8,11,8,6,6,6,
    5,5,5,6,6,6,6,6,6,6,7,8,15,6,12,10,
    13,6,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
    7,7,7,7,7,7,7,7,8,7,8,13,19,13,14,6,
    15,5,6,5,6,5,6,6,6,5,7,7,6,6,6,5,
    6,7,6,5,5,6,7,7,7,7,7,15,11,14,13,28,
    20,22,20,20,22,22,22,23,22,23,23,23,23,23,24,23,
    24,24,22,23,24,23,23,23,23,21,22,23,22,23,23,24,
    22,21,20,22,22,23,23,21,23,22,22,24,21,22,23,23,
    21,21,22,21,23,22,23,23,20,22,22,22,23,22,22,23,
    26,26,20,19,22,23,22,25,26,26,26,27,27,26,24,25,
    19,21,26,27,27,26,27,24,21,21,26,26,28,27,27,27,
    20,24,20,21,22,21,21,23,22,22,25,25,24,24,26,23,
    26,27,26,26,27,27,27,27,27,28,27,27,27,27,27,26
};

typedef struct {
    uint32_t codes[256];
    int counts[31];
    uint32_t first_code[31];
    int offsets[31];
    uint8_t syms[256];
} HuffTbl;

static HuffTbl HUFF;
static bool HUFF_READY = false;

static void huff_init(void) {
    if (HUFF_READY) return;
    memset(&HUFF, 0, sizeof(HUFF));
    for (int s = 0; s < 256; s++) HUFF.counts[HUFF_LENS[s]]++;
    uint32_t code = 0; int off = 0;
    for (int l = 0; l < 31; l++) {
        HUFF.first_code[l] = code;
        HUFF.offsets[l] = off;
        code = (code + (uint32_t)HUFF.counts[l]) << 1;
        off += HUFF.counts[l];
    }
    uint32_t cur_c[31]; int cur_o[31];
    memcpy(cur_c, HUFF.first_code, sizeof(cur_c));
    memcpy(cur_o, HUFF.offsets, sizeof(cur_o));
    for (int s = 0; s < 256; s++) {
        int l = HUFF_LENS[s];
        HUFF.codes[s] = cur_c[l]++;
        HUFF.syms[cur_o[l]++] = (uint8_t)s;
    }
    HUFF_READY = true;
}

static void huff_encode(const uint8_t *data, size_t n, Buf *out) {
    out->len = 0;
    uint64_t acc = 0; int nbits = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t b = data[i];
        int l = HUFF_LENS[b];
        acc = (acc << l) | HUFF.codes[b];
        nbits += l;
        while (nbits >= 8) {
            nbits -= 8;
            buf_push(out, (uint8_t)((acc >> nbits) & 0xFF));
            acc &= (UINT64_C(1) << nbits) - 1;
        }
    }
    if (nbits > 0) {
        int pad = 8 - nbits;
        buf_push(out, (uint8_t)((acc << pad) | ((1u << pad) - 1u)));
    }
}

static int huff_decode(const uint8_t *data, size_t n, Buf *out) {
    out->len = 0;
    uint32_t code = 0; int clen = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t byte_v = data[i];
        for (int bit = 7; bit >= 0; bit--) {
            code = (code << 1) | ((byte_v >> bit) & 1u);
            clen++;
            if (clen > 30) return -1;
            int cnt = HUFF.counts[clen];
            uint32_t fc = HUFF.first_code[clen];
            if (cnt > 0 && code >= fc && code < fc + (uint32_t)cnt) {
                buf_push(out, HUFF.syms[HUFF.offsets[clen] + (int)(code - fc)]);
                code = 0; clen = 0;
            }
        }
    }
    if (clen > 7) return -1;
    if (clen > 0 && code != ((1u << clen) - 1u)) return -1;
    return 0;
}

static void hpack_enc_int(Buf *dst, int pbits, uint8_t mask, uint32_t val) {
    uint32_t mp = (1u << pbits) - 1u;
    if (val < mp) { buf_push(dst, (uint8_t)(mask | val)); return; }
    buf_push(dst, (uint8_t)(mask | mp));
    uint32_t rem = val - mp;
    while (rem >= 128) { buf_push(dst, (uint8_t)((rem & 127u) | 128u)); rem >>= 7; }
    buf_push(dst, (uint8_t)rem);
}

static int hpack_dec_int(const uint8_t *buf, size_t n, size_t off, int pbits, uint32_t *val, size_t *next) {
    if (off >= n) return -1;
    uint32_t mp = (1u << pbits) - 1u;
    uint32_t first = buf[off] & mp;
    if (first < mp) { *val = first; *next = off + 1; return 0; }
    uint32_t v = first;
    size_t pos = off + 1;
    for (int step = 0; step < 6; step++) {
        if (pos >= n) return -1;
        uint8_t b = buf[pos++];
        v += (uint32_t)(b & 127u) << (step * 7);
        if ((b & 128u) == 0) { *val = v; *next = pos; return 0; }
    }
    return -1;
}

static const char *HPACK_ST_NAME[62] = {
    "", ":authority", ":method", ":method", ":path", ":path", ":scheme", ":scheme",
    ":status", ":status", ":status", ":status", ":status", ":status", ":status",
    "accept-charset", "accept-encoding", "accept-language", "accept-ranges", "accept",
    "access-control-allow-origin", "age", "allow", "authorization", "cache-control",
    "content-disposition", "content-encoding", "content-language", "content-length",
    "content-location", "content-range", "content-type", "cookie", "date", "etag",
    "expect", "expires", "from", "host", "if-match", "if-modified-since", "if-none-match",
    "if-range", "if-unmodified-since", "last-modified", "link", "location", "max-forwards",
    "proxy-authenticate", "proxy-authorization", "range", "referer", "refresh", "retry-after",
    "server", "set-cookie", "strict-transport-security", "transfer-encoding", "user-agent",
    "vary", "via", "www-authenticate"
};

static const char *HPACK_ST_VAL[62] = {
    "", "", "GET", "POST", "/", "/index.html", "http", "https",
    "200", "204", "206", "304", "400", "404", "500",
    "", "gzip, deflate"
};

typedef struct {
    HttpHdr dyn[128];
    int head, len;
    int cur_size, max_size;
} HpackCtx;

static void hpack_init(HpackCtx *c, int max_sz) {
    c->head = 0; c->len = 0; c->cur_size = 0; c->max_size = max_sz;
}

static void hpack_dyn_insert(HpackCtx *c, const HttpHdr *h) {
    int esz = (int)(h->name_len + h->value_len + 32);
    if (esz > c->max_size) { c->head = c->len = c->cur_size = 0; return; }
    while (c->cur_size + esz > c->max_size && c->head < c->len) {
        HttpHdr *old = &c->dyn[c->head++];
        c->cur_size -= (int)(old->name_len + old->value_len + 32);
    }
    if (c->len >= 128 && c->head > 0) {
        int live = c->len - c->head;
        memmove(c->dyn, c->dyn + c->head, (size_t)live * sizeof(HttpHdr));
        c->head = 0; c->len = live;
    }
    if (c->len < 128) {
        c->dyn[c->len++] = *h;
        c->cur_size += esz;
    }
}

static int hpack_lookup(const HpackCtx *c, uint32_t idx, HttpHdr *out) {
    if (idx == 0) return -1;
    if (idx <= 61) {
        const char *nm = HPACK_ST_NAME[idx];
        const char *vl = HPACK_ST_VAL[idx] ? HPACK_ST_VAL[idx] : "";
        out->name_len = strlen(nm); memcpy(out->name, nm, out->name_len);
        out->value_len = strlen(vl); memcpy(out->value, vl, out->value_len);
        return 0;
    }
    int k = (int)(idx - 62);
    int live = c->len - c->head;
    if (k >= live) return -1;
    *out = c->dyn[c->len - 1 - k];
    return 0;
}

static void hpack_enc_str(Buf *dst, const uint8_t *raw, size_t len, Buf *tmp) {
    huff_encode(raw, len, tmp);
    hpack_enc_int(dst, 7, 128, (uint32_t)tmp->len);
    buf_append(dst, tmp->data, tmp->len);
}

static void hpack_encode(HpackCtx *c, const HttpHdr *hs, int nh, Buf *out, Buf *tmp) {
    out->len = 0;
    for (int i = 0; i < nh; i++) {
        const HttpHdr *h = &hs[i];
        int ex = 0, nm = 0;
        for (int idx = 1; idx <= 61; idx++) {
            const char *sn = HPACK_ST_NAME[idx];
            if (strlen(sn) == h->name_len && memcmp(sn, h->name, h->name_len) == 0) {
                if (!nm) nm = idx;
                const char *sv = HPACK_ST_VAL[idx] ? HPACK_ST_VAL[idx] : "";
                if (strlen(sv) == h->value_len && memcmp(sv, h->value, h->value_len) == 0) {
                    ex = idx; break;
                }
            }
        }
        if (!ex) {
            int live = c->len - c->head;
            for (int k = 0; k < live; k++) {
                const HttpHdr *e = &c->dyn[c->len - 1 - k];
                if (e->name_len == h->name_len && memcmp(e->name, h->name, h->name_len) == 0) {
                    if (!nm) nm = 62 + k;
                    if (e->value_len == h->value_len && memcmp(e->value, h->value, h->value_len) == 0) {
                        ex = 62 + k; break;
                    }
                }
            }
        }
        if (ex > 0) {
            hpack_enc_int(out, 7, 128, (uint32_t)ex);
        } else if (nm > 0) {
            hpack_enc_int(out, 6, 64, (uint32_t)nm);
            hpack_enc_str(out, (const uint8_t *)h->value, h->value_len, tmp);
            hpack_dyn_insert(c, h);
        } else {
            buf_push(out, 64);
            hpack_enc_str(out, (const uint8_t *)h->name, h->name_len, tmp);
            hpack_enc_str(out, (const uint8_t *)h->value, h->value_len, tmp);
            hpack_dyn_insert(c, h);
        }
    }
}

static int hpack_dec_str(const uint8_t *buf, size_t n, size_t off, char *dst, size_t cap,
                         size_t *out_len, size_t *next, Buf *tmp) {
    if (off >= n) return -1;
    bool is_huff = (buf[off] & 128u) != 0;
    uint32_t slen = 0; size_t p = 0;
    if (hpack_dec_int(buf, n, off, 7, &slen, &p) < 0 || p + slen > n) return -1;
    if (is_huff) {
        if (huff_decode(buf + p, slen, tmp) < 0 || tmp->len > cap) return -1;
        memcpy(dst, tmp->data, tmp->len);
        *out_len = tmp->len;
    } else {
        if (slen > cap) return -1;
        memcpy(dst, buf + p, slen);
        *out_len = slen;
    }
    *next = p + slen;
    return 0;
}

static int hpack_decode(HpackCtx *c, const uint8_t *blk, size_t n, HttpHdr *hs, int max_h,
                        int *nh_out, Buf *tmp) {
    size_t pos = 0;
    int nh = 0;
    while (pos < n) {
        uint8_t b = blk[pos];
        if (b & 128u) {
            uint32_t idx = 0;
            if (nh >= max_h || hpack_dec_int(blk, n, pos, 7, &idx, &pos) < 0) return -1;
            if (hpack_lookup(c, idx, &hs[nh++]) < 0) return -1;
        } else if ((b & 64u) || ((b & 32u) == 0)) {
            bool idx_it = (b & 64u) != 0;
            uint32_t idx = 0;
            if (nh >= max_h || hpack_dec_int(blk, n, pos, idx_it ? 6 : 4, &idx, &pos) < 0) return -1;
            HttpHdr h;
            if (idx == 0) {
                if (hpack_dec_str(blk, n, pos, h.name, sizeof(h.name), &h.name_len, &pos, tmp) < 0) return -1;
            } else {
                if (hpack_lookup(c, idx, &h) < 0) return -1;
            }
            if (hpack_dec_str(blk, n, pos, h.value, sizeof(h.value), &h.value_len, &pos, tmp) < 0) return -1;
            if (idx_it) hpack_dyn_insert(c, &h);
            hs[nh++] = h;
        } else {
            uint32_t sz = 0;
            if (hpack_dec_int(blk, n, pos, 5, &sz, &pos) < 0) return -1;
            c->max_size = (int)sz;
        }
    }
    *nh_out = nh;
    return 0;
}

static void h2_push_frame(Buf *out, uint8_t ftype, uint8_t flags, uint32_t sid,
                          const uint8_t *pl, size_t plen) {
    uint8_t hdr[9] = {
        (uint8_t)((plen >> 16) & 0xFF), (uint8_t)((plen >> 8) & 0xFF), (uint8_t)(plen & 0xFF),
        ftype, flags,
        (uint8_t)((sid >> 24) & 0x7F), (uint8_t)((sid >> 16) & 0xFF),
        (uint8_t)((sid >> 8) & 0xFF), (uint8_t)(sid & 0xFF)
    };
    buf_append(out, hdr, 9);
    buf_append(out, pl, plen);
}

static void h2_encode_response(HpackCtx *enc, uint32_t sid, int status, const HttpHdr *hdrs, int nh,
                               const uint8_t *body, size_t blen, const HttpHdr *tr, int ntr,
                               Buf *out, Buf *hblk, Buf *tmp) {
    HttpHdr all[12];
    int nall = 0;
    all[nall].name_len = 7; memcpy(all[nall].name, ":status", 7);
    all[nall].value_len = (size_t)snprintf(all[nall].value, sizeof(all[nall].value), "%d", status);
    nall++;
    for (int i = 0; i < nh; i++) all[nall++] = hdrs[i];
    hpack_encode(enc, all, nall, hblk, tmp);
    uint8_t hflags = 4u | ((blen == 0 && ntr == 0) ? 1u : 0u);
    h2_push_frame(out, 1, hflags, sid, hblk->data, hblk->len);
    if (blen > 0) {
        size_t pos = 0;
        while (pos < blen) {
            size_t take = (blen - pos <= 16384) ? (blen - pos) : 16384;
            uint8_t dfl = (pos + take >= blen && ntr == 0) ? 1u : 0u;
            h2_push_frame(out, 0, dfl, sid, body + pos, take);
            pos += take;
        }
    }
    if (ntr > 0) {
        hpack_encode(enc, tr, ntr, hblk, tmp);
        h2_push_frame(out, 1, 5u, sid, hblk->data, hblk->len);
    }
}

/* --------------------------------------------------------------------------
 * RFC 9000 QUIC varint/packet/frame + RFC 9114 HTTP/3 + RFC 9204 QPACK
 * -------------------------------------------------------------------------- */

static void quic_put_varint(Buf *dst, uint64_t val) {
    if (val <= 63) buf_push(dst, (uint8_t)val);
    else if (val <= 16383) {
        buf_push(dst, (uint8_t)(0x40u | (val >> 8)));
        buf_push(dst, (uint8_t)(val & 0xFF));
    } else if (val <= 1073741823ULL) {
        buf_push_u32be(dst, (uint32_t)(0x80000000u | val));
    } else {
        for (int i = 7; i >= 0; i--) {
            uint8_t b = (uint8_t)((val >> (i * 8)) & 0xFF);
            buf_push(dst, i == 7 ? (uint8_t)(0xC0u | b) : b);
        }
    }
}

static int quic_get_varint(const uint8_t *buf, size_t n, size_t off, uint64_t *val, size_t *next) {
    if (off >= n) return -1;
    uint8_t b0 = buf[off];
    size_t nb = (size_t)(1u << (b0 >> 6));
    if (off + nb > n) return -1;
    uint64_t v = b0 & 63u;
    for (size_t i = 1; i < nb; i++) v = (v << 8) | buf[off + i];
    *val = v;
    *next = off + nb;
    return 0;
}

typedef struct { const char *name; const char *val; } QpStatic;

static const QpStatic QPACK_ST[99] = {
    {":authority",""}, {":path","/"}, {"age","0"}, {"content-disposition",""},
    {"content-length","0"}, {"cookie",""}, {"date",""}, {"etag",""},
    {"if-modified-since",""}, {"if-none-match",""}, {"last-modified",""}, {"link",""},
    {"location",""}, {"referer",""}, {"set-cookie",""}, {":method","CONNECT"},
    {":method","DELETE"}, {":method","GET"}, {":method","HEAD"}, {":method","OPTIONS"},
    {":method","POST"}, {":method","PUT"}, {":scheme","http"}, {":scheme","https"},
    {":status","103"}, {":status","200"}, {":status","304"}, {":status","404"},
    {":status","503"}, {"accept","*/*"}, {"accept","application/dns-message"},
    {"accept-encoding","gzip, deflate, br"}, {"accept-ranges","bytes"},
    {"access-control-allow-headers","cache-control"}, {"access-control-allow-headers","content-type"},
    {"access-control-allow-origin","*"}, {"cache-control","max-age=0"},
    {"cache-control","max-age=2592000"}, {"cache-control","max-age=604800"},
    {"cache-control","no-cache"}, {"cache-control","no-store"},
    {"cache-control","public, max-age=31536000"}, {"content-encoding","br"},
    {"content-encoding","gzip"}, {"content-type","application/dns-message"},
    {"content-type","application/javascript"}, {"content-type","application/json"},
    {"content-type","application/x-www-form-urlencoded"}, {"content-type","image/gif"},
    {"content-type","image/jpeg"}, {"content-type","image/png"}, {"content-type","text/css"},
    {"content-type","text/html; charset=utf-8"}, {"content-type","text/plain"},
    {"content-type","text/plain;charset=utf-8"}, {"range","bytes=0-"},
    {"strict-transport-security","max-age=31536000"},
    {"strict-transport-security","max-age=31536000; includesubdomains"},
    {"strict-transport-security","max-age=31536000; includesubdomains; preload"},
    {"vary","accept-encoding"}, {"vary","origin"}, {"x-content-type-options","nosniff"},
    {"x-xss-protection","1; mode=block"}, {":status","100"}, {":status","204"},
    {":status","206"}, {":status","302"}, {":status","400"}, {":status","403"},
    {":status","421"}, {":status","425"}, {":status","500"}, {"accept-language",""},
    {"access-control-allow-credentials","FALSE"}, {"access-control-allow-credentials","TRUE"},
    {"access-control-allow-headers","*"}, {"access-control-allow-methods","get"},
    {"access-control-allow-methods","get, post, options"}, {"access-control-allow-methods","options"},
    {"access-control-expose-headers","content-length"}, {"access-control-request-headers","content-type"},
    {"access-control-request-method","get"}, {"access-control-request-method","post"},
    {"alt-svc","clear"}, {"authorization",""},
    {"content-security-policy","script-src 'none'; object-src 'none'; base-uri 'none'"},
    {"early-data","1"}, {"expect-ct",""}, {"forwarded",""}, {"if-range",""}, {"origin",""},
    {"purpose","prefetch"}, {"server",""}, {"timing-allow-origin","*"},
    {"upgrade-insecure-requests","1"}, {"user-agent",""}, {"x-forwarded-for",""},
    {"x-frame-options","deny"}, {"x-frame-options","sameorigin"}
};

static void qpack_encode(const HttpHdr *hs, int nh, Buf *out, Buf *tmp) {
    out->len = 0;
    buf_push(out, 0);
    buf_push(out, 0);
    for (int i = 0; i < nh; i++) {
        const HttpHdr *h = &hs[i];
        int ex = -1, nm = -1;
        for (int k = 0; k < 99; k++) {
            if (strlen(QPACK_ST[k].name) == h->name_len && memcmp(QPACK_ST[k].name, h->name, h->name_len) == 0) {
                if (nm < 0) nm = k;
                if (strlen(QPACK_ST[k].val) == h->value_len && memcmp(QPACK_ST[k].val, h->value, h->value_len) == 0) {
                    ex = k; break;
                }
            }
        }
        if (ex >= 0) {
            hpack_enc_int(out, 6, 0xC0u, (uint32_t)ex);
        } else if (nm >= 0) {
            hpack_enc_int(out, 4, 0x50u, (uint32_t)nm);
            huff_encode((const uint8_t *)h->value, h->value_len, tmp);
            hpack_enc_int(out, 7, 0x80u, (uint32_t)tmp->len);
            buf_append(out, tmp->data, tmp->len);
        } else {
            huff_encode((const uint8_t *)h->name, h->name_len, tmp);
            hpack_enc_int(out, 3, 0x28u, (uint32_t)tmp->len);
            buf_append(out, tmp->data, tmp->len);
            huff_encode((const uint8_t *)h->value, h->value_len, tmp);
            hpack_enc_int(out, 7, 0x80u, (uint32_t)tmp->len);
            buf_append(out, tmp->data, tmp->len);
        }
    }
}

static int qpack_decode(const uint8_t *blk, size_t n, HttpHdr *hs, int max_h, int *nh_out, Buf *tmp) {
    uint32_t ric = 0, db = 0;
    size_t pos = 0;
    if (hpack_dec_int(blk, n, 0, 8, &ric, &pos) < 0) return -1;
    if (hpack_dec_int(blk, n, pos, 7, &db, &pos) < 0) return -1;
    int nh = 0;
    while (pos < n) {
        if (nh >= max_h) return -1;
        uint8_t b = blk[pos];
        if ((b & 0xC0u) == 0xC0u) {
            uint32_t idx = 0;
            if (hpack_dec_int(blk, n, pos, 6, &idx, &pos) < 0 || idx >= 99) return -1;
            hs[nh].name_len = strlen(QPACK_ST[idx].name);
            memcpy(hs[nh].name, QPACK_ST[idx].name, hs[nh].name_len);
            hs[nh].value_len = strlen(QPACK_ST[idx].val);
            memcpy(hs[nh].value, QPACK_ST[idx].val, hs[nh].value_len);
            nh++;
        } else if ((b & 0x50u) == 0x50u) {
            uint32_t idx = 0;
            if (hpack_dec_int(blk, n, pos, 4, &idx, &pos) < 0 || idx >= 99) return -1;
            hs[nh].name_len = strlen(QPACK_ST[idx].name);
            memcpy(hs[nh].name, QPACK_ST[idx].name, hs[nh].name_len);
            if (hpack_dec_str(blk, n, pos, hs[nh].value, sizeof(hs[nh].value), &hs[nh].value_len, &pos, tmp) < 0) return -1;
            nh++;
        } else {
            bool nhuff = (blk[pos] & 0x08u) != 0;
            uint32_t nlen = 0;
            if (hpack_dec_int(blk, n, pos, 3, &nlen, &pos) < 0 || pos + nlen > n) return -1;
            if (nhuff) {
                if (huff_decode(blk + pos, nlen, tmp) < 0) return -1;
                memcpy(hs[nh].name, tmp->data, tmp->len);
                hs[nh].name_len = tmp->len;
            } else {
                memcpy(hs[nh].name, blk + pos, nlen);
                hs[nh].name_len = nlen;
            }
            pos += nlen;
            if (hpack_dec_str(blk, n, pos, hs[nh].value, sizeof(hs[nh].value), &hs[nh].value_len, &pos, tmp) < 0) return -1;
            nh++;
        }
    }
    *nh_out = nh;
    return 0;
}

static void h3_encode_quic_pkt(const uint8_t dcid[4], uint32_t pn, uint64_t sid,
                               const HttpHdr *hs, int nh, const uint8_t *body, size_t blen,
                               Buf *out, Buf *h3w, Buf *qblk, Buf *tmp) {
    qpack_encode(hs, nh, qblk, tmp);
    h3w->len = 0;
    quic_put_varint(h3w, 0x01);
    quic_put_varint(h3w, qblk->len);
    buf_append(h3w, qblk->data, qblk->len);
    if (blen > 0) {
        quic_put_varint(h3w, 0x00);
        quic_put_varint(h3w, blen);
        buf_append(h3w, body, blen);
    }
    out->len = 0;
    buf_push(out, 0x40u);
    buf_append(out, dcid, 4);
    buf_push(out, (uint8_t)(pn & 0xFF));
    buf_push(out, 0x0Bu); /* STREAM | LEN | FIN */
    quic_put_varint(out, sid);
    quic_put_varint(out, h3w->len);
    buf_append(out, h3w->data, h3w->len);
}

/* --------------------------------------------------------------------------
 * Protobuf + gRPC over HTTP/2
 * -------------------------------------------------------------------------- */

static void pb_put_varint(Buf *b, uint64_t v) {
    if (v == 0) { buf_push(b, 0); return; }
    while (v > 0) {
        uint8_t lo = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        buf_push(b, v ? (uint8_t)(lo | 0x80u) : lo);
    }
}

static int pb_get_varint(const uint8_t *buf, size_t n, size_t off, uint64_t *val, size_t *next) {
    uint64_t v = 0;
    for (int s = 0; s < 10; s++) {
        if (off + (size_t)s >= n) return -1;
        uint8_t b = buf[off + (size_t)s];
        v |= (uint64_t)(b & 0x7Fu) << (s * 7);
        if ((b & 0x80u) == 0) { *val = v; *next = off + (size_t)s + 1; return 0; }
    }
    return -1;
}

static void pb_put_varint_field(Buf *b, uint32_t fnum, uint64_t v) {
    pb_put_varint(b, ((uint64_t)fnum << 3) | 0u);
    pb_put_varint(b, v);
}

static void pb_put_fixed32_field(Buf *b, uint32_t fnum, uint32_t v) {
    pb_put_varint(b, ((uint64_t)fnum << 3) | 5u);
    buf_push_u32le(b, v);
}

static void pb_put_len_field(Buf *b, uint32_t fnum, const uint8_t *pl, size_t len) {
    pb_put_varint(b, ((uint64_t)fnum << 3) | 2u);
    pb_put_varint(b, len);
    buf_append(b, pl, len);
}

static void grpc_put_frame(Buf *b, const uint8_t *pl, size_t len) {
    buf_push(b, 0);
    buf_push_u32be(b, (uint32_t)len);
    buf_append(b, pl, len);
}

static void handle_grpc_stream(HpackCtx *enc, uint32_t sid, const HttpHdr *hs, int nh,
                               const uint8_t *body, size_t blen, Buf *out, Buf *rbody,
                               Buf *pb, Buf *hblk, Buf *tmp) {
    const char *path = ""; size_t plen = 0;
    for (int i = 0; i < nh; i++) {
        if (hs[i].name_len == 5 && memcmp(hs[i].name, ":path", 5) == 0) {
            path = hs[i].value; plen = hs[i].value_len;
        }
    }
    rbody->len = 0;
    if (plen == 22 && memcmp(path, "/ArenaService/Baseline", 22) == 0) {
        if (blen >= 5) {
            uint32_t mlen = ((uint32_t)body[1] << 24) | ((uint32_t)body[2] << 16) | ((uint32_t)body[3] << 8) | body[4];
            const uint8_t *msg = body + 5;
            uint64_t a = 0, b = 0;
            size_t pos = 0;
            while (pos < mlen) {
                uint64_t tag = 0, vv = 0;
                if (pb_get_varint(msg, mlen, pos, &tag, &pos) < 0) break;
                uint32_t fn = (uint32_t)(tag >> 3), wt = (uint32_t)(tag & 7);
                if (wt == 0 && pb_get_varint(msg, mlen, pos, &vv, &pos) == 0) {
                    if (fn == 2) a = vv; else if (fn == 3) b = vv;
                }
            }
            pb->len = 0;
            pb_put_len_field(pb, 1, (const uint8_t *)"Hello, World!", 13);
            pb_put_varint_field(pb, 2, a + b);
            pb_put_fixed32_field(pb, 3, crc32_calc(msg, mlen));
            grpc_put_frame(rbody, pb->data, pb->len);
        }
    } else if (plen == 23 && memcmp(path, "/ArenaService/StreamSum", 23) == 0) {
        size_t pos = 0; uint64_t tot = 0, cnt = 0;
        while (pos + 5 <= blen) {
            uint32_t mlen = ((uint32_t)body[pos + 1] << 24) | ((uint32_t)body[pos + 2] << 16)
                          | ((uint32_t)body[pos + 3] << 8) | body[pos + 4];
            const uint8_t *msg = body + pos + 5;
            size_t mp = 0;
            while (mp < mlen) {
                uint64_t tag = 0, vv = 0;
                if (pb_get_varint(msg, mlen, mp, &tag, &mp) < 0) break;
                if ((tag & 7) == 0 && pb_get_varint(msg, mlen, mp, &vv, &mp) == 0 && (tag >> 3) == 1) tot += vv;
            }
            cnt++;
            pos += 5 + mlen;
        }
        pb->len = 0;
        pb_put_varint_field(pb, 1, tot);
        pb_put_varint_field(pb, 2, cnt);
        grpc_put_frame(rbody, pb->data, pb->len);
    } else if (plen == 26 && memcmp(path, "/ArenaService/ServerStream", 26) == 0) {
        uint64_t n = 1;
        if (blen >= 5) {
            uint32_t mlen = ((uint32_t)body[1] << 24) | ((uint32_t)body[2] << 16) | ((uint32_t)body[3] << 8) | body[4];
            size_t mp = 0; uint64_t tag = 0, vv = 0;
            if (pb_get_varint(body + 5, mlen, mp, &tag, &mp) == 0 && (tag & 7) == 0
                && pb_get_varint(body + 5, mlen, mp, &vv, &mp) == 0 && (tag >> 3) == 1) n = vv;
        }
        for (uint64_t i = 0; i < n; i++) {
            pb->len = 0;
            pb_put_varint_field(pb, 1, i);
            pb_put_varint_field(pb, 2, i * i);
            grpc_put_frame(rbody, pb->data, pb->len);
        }
    }
    HttpHdr rh = {"content-type", 12, "application/grpc", 16};
    HttpHdr tr = {"grpc-status", 11, "0", 1};
    h2_encode_response(enc, sid, 200, &rh, 1, rbody->data, rbody->len, &tr, 1, out, hblk, tmp);
}

/* --------------------------------------------------------------------------
 * RFC 6455 WebSocket upgrade + masked frame codec + room broadcast
 * -------------------------------------------------------------------------- */

static void ws_encode_frame(bool fin, uint8_t op, bool masked, const uint8_t mk[4],
                            const uint8_t *pl, size_t plen, Buf *out) {
    out->len = 0;
    buf_push(out, (uint8_t)((fin ? 0x80u : 0u) | op));
    uint8_t mbit = masked ? 0x80u : 0u;
    if (plen <= 125) buf_push(out, (uint8_t)(mbit | plen));
    else if (plen <= 65535) {
        buf_push(out, (uint8_t)(mbit | 126u));
        buf_push(out, (uint8_t)(plen >> 8));
        buf_push(out, (uint8_t)(plen & 0xFF));
    }
    if (masked) {
        buf_append(out, mk, 4);
        buf_reserve(out, plen);
        for (size_t i = 0; i < plen; i++) out->data[out->len++] = pl[i] ^ mk[i & 3];
    } else {
        buf_append(out, pl, plen);
    }
}

static void ws_handle_upgrade(const uint8_t *wire, size_t wlen, H1Req *req, Buf *out) {
    out->len = 0;
    if (h1_parse_request(wire, wlen, 0, req) < 0) return;
    Span key;
    if (!h1_find_header(wire, req, "sec-websocket-key", &key) || key.len != 24) return;
    uint8_t comb[60];
    memcpy(comb, wire + key.off, 24);
    memcpy(comb + 24, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", 36);
    uint8_t dig[20], b64[32];
    sha1_calc(comb, 60, dig);
    size_t bl = base64_encode(dig, 20, b64);
    buf_append_str(out, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ");
    buf_append(out, b64, bl);
    buf_append_str(out, "\r\n\r\n");
}

static void ws_handle_frame(const uint8_t *raw, size_t n, Buf *unmasked, Buf *reply, FnvAcc *acc) {
    if (n < 2) return;
    uint8_t op = raw[0] & 0x0Fu;
    uint8_t len7 = raw[1] & 0x7Fu;
    size_t plen = len7, poff = 2;
    if (len7 == 126) { plen = ((size_t)raw[2] << 8) | raw[3]; poff = 4; }
    const uint8_t *mk = raw + poff;
    const uint8_t *data = raw + poff + 4;
    unmasked->len = 0;
    buf_reserve(unmasked, plen);
    for (size_t i = 0; i < plen; i++) unmasked->data[unmasked->len++] = data[i] ^ mk[i & 3];
    if (op == 9) {
        ws_encode_frame(true, 10, false, NULL, unmasked->data, unmasked->len, reply);
        fnv_fold(acc, reply->data, reply->len, 1);
    } else if (op == 1 || op == 2) {
        ws_encode_frame(true, op, false, NULL, unmasked->data, unmasked->len, reply);
        fnv_fold(acc, reply->data, reply->len, 1);
        for (int m = 0; m < 3; m++) fnv_fold(acc, reply->data, reply->len, 0);
    }
}

/* --------------------------------------------------------------------------
 * Fixtures & 13-workload benchmark runner + live TCP server
 * -------------------------------------------------------------------------- */

static int workload_id(const char *w) {
    if (strcmp(w, "h1_plaintext") == 0) return 1;
    if (strcmp(w, "h1_json") == 0) return 2;
    if (strcmp(w, "h1_pipeline") == 0) return 3;
    if (strcmp(w, "h1_chunked_upload") == 0) return 4;
    if (strcmp(w, "h1_multipart") == 0) return 5;
    if (strcmp(w, "h1_gzip") == 0) return 6;
    if (strcmp(w, "h1_static_etag") == 0) return 7;
    if (strcmp(w, "h1_db_queries") == 0) return 8;
    if (strcmp(w, "h1_db_updates") == 0) return 9;
    if (strcmp(w, "h2_multiplex") == 0) return 10;
    if (strcmp(w, "h3_quic") == 0) return 11;
    if (strcmp(w, "grpc_h2") == 0) return 12;
    if (strcmp(w, "ws_room") == 0) return 13;
    if (strcmp(w, "h1_routing") == 0) return 14;
    if (strcmp(w, "h1_headers") == 0) return 15;
    return 0;
}

static int reqs_per_iter(int wid) {
    switch (wid) {
        case 3: return 16; case 7: return 2; case 8: return 2; case 14: return 2;
        case 10: return 8; case 11: return 4; case 12: return 3; case 13: return 5;
        default: return 1;
    }
}

typedef struct {
    int wid, rpi;
    Router router;
    ArenaDb db;
    Buf wire;
    Buf h3_pkts[4];
    Buf ws_frames[4];
    H1Req req;
    HttpResp resp;
    Buf out, tmp, hblk, h3w, gz, pb, rbody;
} BenchCtx;

static void build_fixtures(BenchCtx *ctx, int wid) {
    ctx->wid = wid;
    ctx->rpi = reqs_per_iter(wid);
    arena_router_init(&ctx->router);
    arena_db_init(&ctx->db, 100);
    buf_init(&ctx->wire, 1024);
    buf_init(&ctx->req.decoded_body, 512);
    buf_init(&ctx->resp.body, 512);
    buf_init(&ctx->out, 4096);
    buf_init(&ctx->tmp, 512);
    buf_init(&ctx->hblk, 512);
    buf_init(&ctx->h3w, 512);
    buf_init(&ctx->gz, 512);
    buf_init(&ctx->pb, 256);
    buf_init(&ctx->rbody, 512);
    for (int i = 0; i < 4; i++) { buf_init(&ctx->h3_pkts[i], 256); buf_init(&ctx->ws_frames[i], 256); }

    if (wid == 1) buf_append_str(&ctx->wire, "GET /baseline11?a=10&b=32 HTTP/1.1\r\nHost: arena.zed\r\n\r\n");
    else if (wid == 2) buf_append_str(&ctx->wire, "GET /json HTTP/1.1\r\nHost: arena.zed\r\n\r\n");
    else if (wid == 3) {
        const char *blk = "GET /baseline11?a=10&b=32 HTTP/1.1\r\nHost: arena.zed\r\n\r\n"
                          "GET /json HTTP/1.1\r\nHost: arena.zed\r\n\r\n"
                          "POST /baseline11 HTTP/1.1\r\nHost: arena.zed\r\nContent-Length: 8\r\n\r\necho-zed"
                          "GET /db/5 HTTP/1.1\r\nHost: arena.zed\r\n\r\n";
        for (int i = 0; i < 4; i++) buf_append_str(&ctx->wire, blk);
    } else if (wid == 4) {
        buf_append_str(&ctx->wire, "POST /upload HTTP/1.1\r\nHost: arena.zed\r\nTransfer-Encoding: chunked\r\n\r\n");
        uint8_t pl[256];
        for (int i = 0; i < 256; i++) pl[i] = (uint8_t)(65 + (i * 7 + 3) % 26);
        for (int off = 0; off < 256; off += 64) {
            buf_append_str(&ctx->wire, "40\r\n");
            buf_append(&ctx->wire, pl + off, 64);
            buf_append_str(&ctx->wire, "\r\n");
        }
        buf_append_str(&ctx->wire, "0\r\n\r\n");
    } else if (wid == 5) {
        Buf body; buf_init(&body, 512);
        buf_append_str(&body, "--ZEDARENA\r\nContent-Disposition: form-data; name=\"file\"; filename=\"payload.bin\"\r\nContent-Type: application/octet-stream\r\n\r\n");
        for (int i = 0; i < 128; i++) buf_push(&body, (uint8_t)(48 + (i * 11 + 5) % 42));
        buf_append_str(&body, "\r\n--ZEDARENA\r\nContent-Disposition: form-data; name=\"meta\"\r\n\r\n");
        for (int i = 0; i < 64; i++) buf_push(&body, (uint8_t)(97 + (i * 5 + 1) % 26));
        buf_append_str(&body, "\r\n--ZEDARENA--\r\n");
        buf_append_str(&ctx->wire, "POST /upload HTTP/1.1\r\nHost: arena.zed\r\nContent-Type: multipart/form-data; boundary=ZEDARENA\r\nContent-Length: ");
        buf_append_uint(&ctx->wire, body.len);
        buf_append_str(&ctx->wire, "\r\n\r\n");
        buf_append(&ctx->wire, body.data, body.len);
        buf_free(&body);
    } else if (wid == 6) {
        buf_append_str(&ctx->wire, "GET /static/index.html HTTP/1.1\r\nHost: arena.zed\r\nAccept-Encoding: br, gzip, deflate\r\n\r\n");
    } else if (wid == 7) {
        buf_append_str(&ctx->wire, "GET /static/index.html HTTP/1.1\r\nHost: arena.zed\r\n\r\n");
        buf_append_str(&ctx->wire, "GET /static/index.html HTTP/1.1\r\nHost: arena.zed\r\nIf-None-Match: ");
        buf_append_str(&ctx->wire, STATIC_FILES[0].etag);
        buf_append_str(&ctx->wire, "\r\n\r\n");
    } else if (wid == 8) {
        buf_append_str(&ctx->wire, "GET /db/7 HTTP/1.1\r\nHost: arena.zed\r\n\r\nGET /queries?id=3&queries=10 HTTP/1.1\r\nHost: arena.zed\r\n\r\n");
    } else if (wid == 9) {
        buf_append_str(&ctx->wire, "GET /updates?id=1&queries=10 HTTP/1.1\r\nHost: arena.zed\r\n\r\n");
    } else if (wid == 14) {
        buf_append_str(&ctx->wire, "GET /users/42/posts/1337 HTTP/1.1\r\nHost: arena.zed\r\n\r\nGET /missing/route HTTP/1.1\r\nHost: arena.zed\r\n\r\n");
    } else if (wid == 15) {
        buf_append_str(&ctx->wire, "GET /headers HTTP/1.1\r\nHost: arena.zed\r\nX-Request-Id: req-9042\r\nx-arena-token: tok_alpha_7\r\nCOOKIE: sid=abc123; theme=dark\r\nUser-Agent: HttpArena/1.0\r\nX-Custom-One: v1\r\nX-Custom-Two: v2\r\n\r\n");
    } else if (wid == 10) {
        const char *paths[4] = {"/json", "/baseline11?a=10&b=32", "/db/5", "/queries?id=1&queries=4"};
        HpackCtx enc; hpack_init(&enc, 4096);
        for (int i = 0; i < 8; i++) {
            HttpHdr hs[2] = {{":method", 7, "GET", 3}, {":path", 5, "", 0}};
            hs[1].value_len = strlen(paths[i % 4]);
            memcpy(hs[1].value, paths[i % 4], hs[1].value_len);
            hpack_encode(&enc, hs, 2, &ctx->hblk, &ctx->tmp);
            h2_push_frame(&ctx->wire, 1, 5, (uint32_t)(i * 2 + 1), ctx->hblk.data, ctx->hblk.len);
        }
    } else if (wid == 11) {
        const char *paths[4] = {"/json", "/baseline11?a=10&b=32", "/db/5", "/queries?id=1&queries=4"};
        const uint8_t dcid[4] = {10, 20, 30, 40};
        for (int i = 0; i < 4; i++) {
            HttpHdr hs[2] = {{":method", 7, "GET", 3}, {":path", 5, "", 0}};
            hs[1].value_len = strlen(paths[i]);
            memcpy(hs[1].value, paths[i], hs[1].value_len);
            h3_encode_quic_pkt(dcid, (uint32_t)(i + 1), (uint64_t)(i * 4), hs, 2, NULL, 0,
                               &ctx->h3_pkts[i], &ctx->h3w, &ctx->hblk, &ctx->tmp);
        }
    } else if (wid == 12) {
        const char *paths[3] = {"/ArenaService/Baseline", "/ArenaService/StreamSum", "/ArenaService/ServerStream"};
        HpackCtx enc; hpack_init(&enc, 4096);
        for (int s = 0; s < 3; s++) {
            HttpHdr hs[3] = {{":method", 7, "POST", 4}, {":path", 5, "", 0}, {"content-type", 12, "application/grpc", 16}};
            hs[1].value_len = strlen(paths[s]);
            memcpy(hs[1].value, paths[s], hs[1].value_len);
            hpack_encode(&enc, hs, 3, &ctx->hblk, &ctx->tmp);
            h2_push_frame(&ctx->wire, 1, 4, (uint32_t)(s * 2 + 1), ctx->hblk.data, ctx->hblk.len);
            ctx->rbody.len = 0;
            if (s == 0) {
                ctx->pb.len = 0; pb_put_varint_field(&ctx->pb, 2, 17); pb_put_varint_field(&ctx->pb, 3, 25);
                grpc_put_frame(&ctx->rbody, ctx->pb.data, ctx->pb.len);
            } else if (s == 1) {
                uint64_t vals[3] = {10, 20, 12};
                for (int k = 0; k < 3; k++) {
                    ctx->pb.len = 0; pb_put_varint_field(&ctx->pb, 1, vals[k]);
                    grpc_put_frame(&ctx->rbody, ctx->pb.data, ctx->pb.len);
                }
            } else {
                ctx->pb.len = 0; pb_put_varint_field(&ctx->pb, 1, 4);
                grpc_put_frame(&ctx->rbody, ctx->pb.data, ctx->pb.len);
            }
            h2_push_frame(&ctx->wire, 0, 1, (uint32_t)(s * 2 + 1), ctx->rbody.data, ctx->rbody.len);
        }
    } else if (wid == 13) {
        buf_append_str(&ctx->wire,
            "GET /ws HTTP/1.1\r\nHost: arena.zed\r\nUpgrade: websocket\r\n"
            "Connection: keep-alive, Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n");
        const uint8_t mk[4] = {0x37, 0xFA, 0x21, 0x3D};
        uint8_t bin[128];
        for (int i = 0; i < 128; i++) bin[i] = (uint8_t)((i * 31 + 7) & 255);
        ws_encode_frame(true, 1, true, mk, (const uint8_t *)"hello-arena-room-broadcast", 26, &ctx->ws_frames[0]);
        ws_encode_frame(true, 2, true, mk, bin, 128, &ctx->ws_frames[1]);
        ws_encode_frame(true, 9, true, mk, (const uint8_t *)"keepalive", 9, &ctx->ws_frames[2]);
        ws_encode_frame(true, 1, true, mk, (const uint8_t *)"final-frame", 11, &ctx->ws_frames[3]);
    }
}

static void run_batch(BenchCtx *ctx, FnvAcc *acc, int steps) {
    const uint8_t dcid[4] = {10, 20, 30, 40};
    for (int it = 0; it < steps; it++) {
        if (ctx->wid <= 9 || ctx->wid == 14 || ctx->wid == 15) {
            handle_http1_wire(&ctx->router, &ctx->db, ctx->wire.data, ctx->wire.len,
                              &ctx->out, &ctx->req, &ctx->resp, &ctx->gz);
            fnv_fold(acc, ctx->out.data, ctx->out.len, (uint64_t)ctx->rpi);
        } else if (ctx->wid == 10) {
            HpackCtx enc, dec; hpack_init(&enc, 4096); hpack_init(&dec, 4096);
            ctx->out.len = 0;
            size_t pos = 0; uint64_t handled = 0;
            while (pos + 9 <= ctx->wire.len) {
                size_t plen = ((size_t)ctx->wire.data[pos] << 16) | ((size_t)ctx->wire.data[pos + 1] << 8) | ctx->wire.data[pos + 2];
                uint8_t ft = ctx->wire.data[pos + 3], fl = ctx->wire.data[pos + 4];
                uint32_t sid = (((uint32_t)ctx->wire.data[pos + 5] & 0x7Fu) << 24) | ((uint32_t)ctx->wire.data[pos + 6] << 16)
                             | ((uint32_t)ctx->wire.data[pos + 7] << 8) | ctx->wire.data[pos + 8];
                if (ft == 1 && (fl & 5) == 5) {
                    HttpHdr hs[16]; int nh = 0;
                    if (hpack_decode(&dec, ctx->wire.data + pos + 9, plen, hs, 16, &nh, &ctx->tmp) == 0) {
                        int mid = -1; const uint8_t *tgt = NULL; size_t tlen = 0;
                        for (int k = 0; k < nh; k++) {
                            if (hs[k].name_len == 7 && memcmp(hs[k].name, ":method", 7) == 0)
                                mid = method_id((const uint8_t *)hs[k].value, (Span){0, hs[k].value_len});
                            else if (hs[k].name_len == 5 && memcmp(hs[k].name, ":path", 5) == 0) {
                                tgt = (const uint8_t *)hs[k].value; tlen = hs[k].value_len;
                            }
                        }
                        size_t qp = tlen;
                        for (size_t k = 0; k < tlen; k++) if (tgt[k] == '?') { qp = k; break; }
                        dispatch_core(&ctx->router, &ctx->db, mid, tgt, qp,
                                      qp < tlen ? tgt + qp + 1 : NULL, qp < tlen ? tlen - qp - 1 : 0,
                                      NULL, 0, true, &ctx->resp);
                        h2_encode_response(&enc, sid, ctx->resp.status, ctx->resp.headers, ctx->resp.nheaders,
                                           ctx->resp.body.data, ctx->resp.body.len, NULL, 0,
                                           &ctx->out, &ctx->hblk, &ctx->tmp);
                        handled++;
                    }
                }
                pos += 9 + plen;
            }
            fnv_fold(acc, ctx->out.data, ctx->out.len, handled);
        } else if (ctx->wid == 11) {
            for (int j = 0; j < 4; j++) {
                const uint8_t *pkt = ctx->h3_pkts[j].data;
                size_t pn = ctx->h3_pkts[j].len;
                if (pn < 7) continue;
                size_t p = 6; /* 1-byte hdr + 4 dcid + 1 pn */
                uint8_t qft = pkt[p++];
                uint64_t sid = 0, slen = 0;
                if ((qft & 0xF8u) != 0x08u || quic_get_varint(pkt, pn, p, &sid, &p) < 0) continue;
                if (quic_get_varint(pkt, pn, p, &slen, &p) < 0 || p + slen > pn) continue;
                size_t sp = p, send = p + (size_t)slen;
                HttpHdr hs[16]; int nh = 0;
                while (sp < send) {
                    uint64_t hft = 0, hfl = 0;
                    if (quic_get_varint(pkt, send, sp, &hft, &sp) < 0 || quic_get_varint(pkt, send, sp, &hfl, &sp) < 0) break;
                    if (hft == 0x01) qpack_decode(pkt + sp, (size_t)hfl, hs, 16, &nh, &ctx->tmp);
                    sp += (size_t)hfl;
                }
                int mid = -1; const uint8_t *tgt = NULL; size_t tlen = 0;
                for (int k = 0; k < nh; k++) {
                    if (hs[k].name_len == 7 && memcmp(hs[k].name, ":method", 7) == 0)
                        mid = method_id((const uint8_t *)hs[k].value, (Span){0, hs[k].value_len});
                    else if (hs[k].name_len == 5 && memcmp(hs[k].name, ":path", 5) == 0) {
                        tgt = (const uint8_t *)hs[k].value; tlen = hs[k].value_len;
                    }
                }
                size_t qp = tlen;
                for (size_t k = 0; k < tlen; k++) if (tgt[k] == '?') { qp = k; break; }
                dispatch_core(&ctx->router, &ctx->db, mid, tgt, qp,
                              qp < tlen ? tgt + qp + 1 : NULL, qp < tlen ? tlen - qp - 1 : 0,
                              NULL, 0, true, &ctx->resp);
                HttpHdr rh[8]; int nrh = 0;
                rh[nrh].name_len = 7; memcpy(rh[nrh].name, ":status", 7);
                rh[nrh].value_len = (size_t)snprintf(rh[nrh].value, sizeof(rh[nrh].value), "%d", ctx->resp.status);
                nrh++;
                for (int k = 0; k < ctx->resp.nheaders; k++) rh[nrh++] = ctx->resp.headers[k];
                h3_encode_quic_pkt(dcid, (uint32_t)(10 + j), sid, rh, nrh,
                                   ctx->resp.body.data, ctx->resp.body.len,
                                   &ctx->out, &ctx->h3w, &ctx->hblk, &ctx->tmp);
                fnv_fold(acc, ctx->out.data, ctx->out.len, 1);
            }
        } else if (ctx->wid == 12) {
            HpackCtx enc, dec; hpack_init(&enc, 4096); hpack_init(&dec, 4096);
            ctx->out.len = 0;
            size_t pos = 0; uint64_t handled = 0;
            HttpHdr cur_hs[16]; int cur_nh = 0;
            while (pos + 9 <= ctx->wire.len) {
                size_t plen = ((size_t)ctx->wire.data[pos] << 16) | ((size_t)ctx->wire.data[pos + 1] << 8) | ctx->wire.data[pos + 2];
                uint8_t ft = ctx->wire.data[pos + 3], fl = ctx->wire.data[pos + 4];
                uint32_t sid = (((uint32_t)ctx->wire.data[pos + 5] & 0x7Fu) << 24) | ((uint32_t)ctx->wire.data[pos + 6] << 16)
                             | ((uint32_t)ctx->wire.data[pos + 7] << 8) | ctx->wire.data[pos + 8];
                if (ft == 1) {
                    hpack_decode(&dec, ctx->wire.data + pos + 9, plen, cur_hs, 16, &cur_nh, &ctx->tmp);
                } else if (ft == 0 && (fl & 1)) {
                    handle_grpc_stream(&enc, sid, cur_hs, cur_nh, ctx->wire.data + pos + 9, plen,
                                       &ctx->out, &ctx->rbody, &ctx->pb, &ctx->hblk, &ctx->tmp);
                    handled++;
                }
                pos += 9 + plen;
            }
            fnv_fold(acc, ctx->out.data, ctx->out.len, handled);
        } else if (ctx->wid == 13) {
            ws_handle_upgrade(ctx->wire.data, ctx->wire.len, &ctx->req, &ctx->out);
            fnv_fold(acc, ctx->out.data, ctx->out.len, 1);
            for (int j = 0; j < 4; j++) {
                ws_handle_frame(ctx->ws_frames[j].data, ctx->ws_frames[j].len, &ctx->tmp, &ctx->out, acc);
            }
        }
    }
}

static int cmp_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static int run_serve(int port, int max_conns) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return 1;
    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(fd, 128) < 0) {
        close(fd); return 1;
    }
    socklen_t alen = sizeof(addr);
    getsockname(fd, (struct sockaddr *)&addr, &alen);
    printf("LISTENING 127.0.0.1:%u\n", (unsigned)ntohs(addr.sin_port));
    fflush(stdout);

    BenchCtx ctx; build_fixtures(&ctx, 1);
    uint8_t rbuf[65536];
    for (int c = 0; max_conns <= 0 || c < max_conns; c++) {
        int cli = accept(fd, NULL, NULL);
        if (cli < 0) break;
        for (int req_b = 0; req_b < 1024; req_b++) {
            ssize_t n = recv(cli, rbuf, sizeof(rbuf), 0);
            if (n <= 0) break;
            bool ka = handle_http1_wire(&ctx.router, &ctx.db, rbuf, (size_t)n, &ctx.out, &ctx.req, &ctx.resp, &ctx.gz);
            ssize_t w = ctx.out.len > 0 ? send(cli, ctx.out.data, ctx.out.len, 0) : 0;
            if (!ka || w <= 0) break;
        }
        close(cli);
    }
    close(fd);
    return 0;
}

int main(int argc, char **argv) {
    crc32_init();
    huff_init();
    static_files_init();
    const char *workload = "h1_plaintext";
    int iters = 100, port = 8080, max_conns = 2;
    bool timing = false, serve = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--workload") == 0 && i + 1 < argc) workload = argv[++i];
        else if (strcmp(argv[i], "--iters") == 0 && i + 1 < argc) iters = atoi(argv[++i]);
        else if (strcmp(argv[i], "--timing") == 0) timing = true;
        else if (strcmp(argv[i], "--serve") == 0) serve = true;
        else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = atoi(argv[++i]);
        else if (strcmp(argv[i], "--max-conns") == 0 && i + 1 < argc) max_conns = atoi(argv[++i]);
    }
    if (serve) return run_serve(port, max_conns);
    int wid = workload_id(workload);
    if (wid == 0) { fprintf(stderr, "ERROR: unknown workload %s\n", workload); return 2; }
    BenchCtx ctx;
    build_fixtures(&ctx, wid);
    FnvAcc acc = {UINT64_C(14695981039346656037), 0, 0};
    if (timing && iters > 0) {
        int nb = 10;
        int base = iters / nb, rem = iters % nb;
        uint64_t lats[10]; int nlat = 0;
        uint64_t t_start = mono_ns();
        for (int b = 0; b < nb; b++) {
            int step = base + (b < rem ? 1 : 0);
            uint64_t t0 = mono_ns();
            if (step > 0) run_batch(&ctx, &acc, step);
            uint64_t t1 = mono_ns();
            if (step > 0) {
                uint64_t pr = (t1 - t0) / (uint64_t)(step * ctx.rpi);
                if (pr > 0) lats[nlat++] = pr;
            }
        }
        uint64_t elapsed = mono_ns() - t_start;
        if (nlat == 0) { lats[0] = 0; nlat = 1; }
        qsort(lats, (size_t)nlat, sizeof(uint64_t), cmp_u64);
        int i50 = (nlat * 50 + 99) / 100 - 1; if (i50 < 0) i50 = 0;
        int i99 = (nlat * 99 + 99) / 100 - 1; if (i99 < 0) i99 = 0;
        int i999 = (nlat * 999 + 999) / 1000 - 1; if (i999 < 0) i999 = 0;
        fprintf(stderr, "TIMING elapsed_ns=%" PRIu64 " p50_ns=%" PRIu64 " p99_ns=%" PRIu64
                " p999_ns=%" PRIu64 " batches=%d batch_ns=",
                elapsed, lats[i50], lats[i99], lats[i999], nlat);
        for (int i = 0; i < nlat; i++) fprintf(stderr, "%s%" PRIu64, i ? "," : "", lats[i]);
        fputc('\n', stderr);
    } else if (iters > 0) {
        run_batch(&ctx, &acc, iters);
    }
    printf("workload=%s iters=%d reqs=%" PRIu64 " bytes=%" PRIu64 " fnv64=%016" PRIx64 "\n",
           workload, iters, acc.reqs, acc.bytes, acc.fnv);
    return 0;
}
