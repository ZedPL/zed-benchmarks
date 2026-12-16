/*
 * Deterministic HTTP parameterized path router (12 routes) + lightweight JSON
 * payload field extractor (`s0_json_router`) — clean, idiomatic C11 baseline.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_REQS = 65536,
    MIN_REQS = 16,
    MAX_REQS = 10000000,
    NUM_GEN_CASES = 13,
    ROUTE_NOT_FOUND = 12,
    MAX_SEGS = 8,
    MAX_PATH_LEN = 128,
    MAX_BODY_LEN = 128,
    METHOD_GET = 0,
    METHOD_POST = 1,
    METHOD_PUT = 2,
    METHOD_DELETE = 3,
    PARAM_MOD = 9999,
    QTY_MOD = 500,
    PRIO_MOD = 8,
    TAG_COUNT = 8,
    TAG_HASH_MASK = 65535,
    TAG_HASH_MULT = 31,
    CHK_MULT = 31,
    LCG_SEED = 2026,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    ROUTE_SHIFT = 16,
    P1_SHIFT = 8,
    P2_SHIFT = 12,
    QTY_SHIFT = 6,
    TAG_SHIFT = 20
};

static const uint64_t MASK56 = UINT64_C(72057594037927935);

static const char *const TAG_TABLE[TAG_COUNT] = {
    "ok", "new", "run", "wait", "done", "hold", "sync", "ping"
};

typedef struct {
    const char *ptr;
    int len;
} Slice;

typedef struct {
    int route_id;
    int param1;
    int param2;
} RouteMatch;

typedef struct {
    int qty;
    int prio;
    int tag_hash;
} JsonFields;

static int parse_reqs(const char *arg, int fallback) {
    if (!arg || !*arg) {
        return fallback;
    }
    char *end = NULL;
    long v = strtol(arg, &end, 10);
    if (end == arg) {
        return fallback;
    }
    if (v < MIN_REQS) {
        return MIN_REQS;
    }
    if (v > MAX_REQS) {
        return MAX_REQS;
    }
    return (int)v;
}

static int slice_eq(Slice s, const char *lit) {
    int n = (int)strlen(lit);
    return s.len == n && memcmp(s.ptr, lit, (size_t)n) == 0;
}

static int slice_parse_int(Slice s, int *out) {
    if (s.len <= 0) {
        return 0;
    }
    int acc = 0;
    for (int i = 0; i < s.len; i++) {
        unsigned char c = (unsigned char)s.ptr[i];
        if (c < '0' || c > '9') {
            return 0;
        }
        acc = acc * 10 + (int)(c - '0');
    }
    *out = acc;
    return 1;
}

static int split_path(const char *path, int len, Slice segs[MAX_SEGS]) {
    int count = 0;
    int i = 0;
    while (i < len && count < MAX_SEGS) {
        while (i < len && path[i] == '/') {
            i++;
        }
        int start = i;
        while (i < len && path[i] != '/') {
            i++;
        }
        if (i > start) {
            segs[count].ptr = path + start;
            segs[count].len = i - start;
            count++;
        }
    }
    return count;
}

static RouteMatch match_route(int method, const char *path, int len) {
    Slice segs[MAX_SEGS];
    int n = split_path(path, len, segs);
    RouteMatch miss = {ROUTE_NOT_FOUND, 0, 0};

    if (n == 1 && method == METHOD_GET && slice_eq(segs[0], "health")) {
        return (RouteMatch){0, 0, 0};
    }
    if (n < 3 || !slice_eq(segs[0], "api") || !slice_eq(segs[1], "v1")) {
        return miss;
    }
    if (n == 3 && method == METHOD_GET && slice_eq(segs[2], "status")) {
        return (RouteMatch){1, 0, 0};
    }
    if (n == 4 && slice_eq(segs[2], "items")) {
        int id = 0;
        if (!slice_parse_int(segs[3], &id)) {
            return miss;
        }
        if (method == METHOD_GET) return (RouteMatch){2, id, 0};
        if (method == METHOD_POST) return (RouteMatch){3, id, 0};
        if (method == METHOD_DELETE) return (RouteMatch){4, id, 0};
        return miss;
    }
    if (n == 4 && method == METHOD_GET && slice_eq(segs[2], "users")) {
        int uid = 0;
        if (slice_parse_int(segs[3], &uid)) return (RouteMatch){5, uid, 0};
        return miss;
    }
    if (n == 5 && method == METHOD_POST && slice_eq(segs[2], "users") &&
        slice_eq(segs[4], "profile")) {
        int uid = 0;
        if (slice_parse_int(segs[3], &uid)) return (RouteMatch){6, uid, 0};
        return miss;
    }
    if (n == 6 && slice_eq(segs[2], "accounts") && slice_eq(segs[4], "orders")) {
        int id = 0, oid = 0;
        if (!slice_parse_int(segs[3], &id) || !slice_parse_int(segs[5], &oid)) {
            return miss;
        }
        if (method == METHOD_GET) return (RouteMatch){7, id, oid};
        if (method == METHOD_POST) return (RouteMatch){8, id, oid};
        return miss;
    }
    if (n == 6 && method == METHOD_GET && slice_eq(segs[2], "orgs") &&
        slice_eq(segs[4], "projects")) {
        int org = 0, pid = 0;
        if (slice_parse_int(segs[3], &org) && slice_parse_int(segs[5], &pid)) {
            return (RouteMatch){9, org, pid};
        }
        return miss;
    }
    if (n == 7 && method == METHOD_PUT && slice_eq(segs[2], "orgs") &&
        slice_eq(segs[4], "projects") && slice_eq(segs[6], "settings")) {
        int org = 0, pid = 0;
        if (slice_parse_int(segs[3], &org) && slice_parse_int(segs[5], &pid)) {
            return (RouteMatch){10, org, pid};
        }
        return miss;
    }
    if (n == 6 && method == METHOD_GET && slice_eq(segs[2], "metrics") &&
        slice_eq(segs[4], "nodes")) {
        int reg = 0, nid = 0;
        if (slice_parse_int(segs[3], &reg) && slice_parse_int(segs[5], &nid)) {
            return (RouteMatch){11, reg, nid};
        }
        return miss;
    }
    return miss;
}

static int find_key_value_start(const char *json, int len, const char *key) {
    int klen = (int)strlen(key);
    for (int i = 0; i + klen + 2 < len; i++) {
        if (json[i] == '"' && memcmp(json + i + 1, key, (size_t)klen) == 0 &&
            json[i + 1 + klen] == '"' && json[i + 2 + klen] == ':') {
            return i + 3 + klen;
        }
    }
    return -1;
}

static int scan_json_int(const char *json, int len, const char *key) {
    int pos = find_key_value_start(json, len, key);
    if (pos < 0) return 0;
    int acc = 0;
    while (pos < len && json[pos] >= '0' && json[pos] <= '9') {
        acc = acc * 10 + (json[pos] - '0');
        pos++;
    }
    return acc;
}

static int scan_json_str_hash(const char *json, int len, const char *key) {
    int pos = find_key_value_start(json, len, key);
    if (pos < 0 || pos >= len || json[pos] != '"') return 0;
    pos++;
    int h = 0;
    while (pos < len && json[pos] != '"') {
        h = (h * TAG_HASH_MULT + (unsigned char)json[pos]) & TAG_HASH_MASK;
        pos++;
    }
    return h;
}

static JsonFields extract_json(const char *json, int len) {
    JsonFields f;
    f.qty = scan_json_int(json, len, "qty");
    f.prio = scan_json_int(json, len, "prio");
    f.tag_hash = scan_json_str_hash(json, len, "tag");
    return f;
}

static int build_request(int route_case, int p1, int p2, int qty, int prio, int tag_idx,
                         char *path_buf, int *path_len, char *body_buf, int *body_len) {
    int method = METHOD_GET;
    switch (route_case) {
        case 0:
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/health");
            break;
        case 1:
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/status");
            break;
        case 2:
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/items/%d", p1);
            break;
        case 3:
            method = METHOD_POST;
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/items/%d", p1);
            break;
        case 4:
            method = METHOD_DELETE;
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/items/%d", p1);
            break;
        case 5:
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/users/%d", p1);
            break;
        case 6:
            method = METHOD_POST;
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/users/%d/profile", p1);
            break;
        case 7:
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/accounts/%d/orders/%d", p1, p2);
            break;
        case 8:
            method = METHOD_POST;
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/accounts/%d/orders/%d", p1, p2);
            break;
        case 9:
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/orgs/%d/projects/%d", p1, p2);
            break;
        case 10:
            method = METHOD_PUT;
            *path_len = snprintf(path_buf, MAX_PATH_LEN,
                                 "/api/v1/orgs/%d/projects/%d/settings", p1, p2);
            break;
        case 11:
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/metrics/%d/nodes/%d", p1, p2);
            break;
        default:
            *path_len = snprintf(path_buf, MAX_PATH_LEN, "/api/v1/unknown/%d", p1);
            break;
    }
    *body_len = snprintf(body_buf, MAX_BODY_LEN,
                         "{\"qty\":%d,\"tag\":\"%s\",\"prio\":%d,\"id\":%d}",
                         qty, TAG_TABLE[tag_idx], prio, p1);
    return method;
}

int main(int argc, char **argv) {
    int total_reqs = (argc >= 2) ? parse_reqs(argv[1], DEFAULT_REQS) : DEFAULT_REQS;

    uint64_t rng = LCG_SEED;
    int matched = 0;
    int missed = 0;
    uint64_t param_sum = 0;
    uint64_t chk = 0;
    char path_buf[MAX_PATH_LEN];
    char body_buf[MAX_BODY_LEN];

    for (int i = 0; i < total_reqs; i++) {
        rng = (rng * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        int route_case = (int)((rng >> ROUTE_SHIFT) % NUM_GEN_CASES);
        int p1 = (int)((rng >> P1_SHIFT) % PARAM_MOD) + 1;
        rng = (rng * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        int p2 = (int)((rng >> P2_SHIFT) % PARAM_MOD) + 1;
        int qty = (int)((rng >> QTY_SHIFT) % QTY_MOD) + 1;
        int prio = (int)(rng % PRIO_MOD);
        int tag_idx = (int)((rng >> TAG_SHIFT) % TAG_COUNT);

        int path_len = 0, body_len = 0;
        int method = build_request(route_case, p1, p2, qty, prio, tag_idx,
                                   path_buf, &path_len, body_buf, &body_len);
        RouteMatch rm = match_route(method, path_buf, path_len);
        JsonFields jf = extract_json(body_buf, body_len);

        if (rm.route_id == ROUTE_NOT_FOUND) {
            missed++;
        } else {
            matched++;
        }
        param_sum = (param_sum + (uint64_t)rm.param1 + (uint64_t)rm.param2) & MASK56;
        chk = (chk * (uint64_t)CHK_MULT
               + (uint64_t)(rm.route_id + 1)
               + (uint64_t)rm.param1
               + (uint64_t)rm.param2
               + (uint64_t)jf.qty
               + (uint64_t)jf.prio
               + (uint64_t)jf.tag_hash)
              & MASK56;
    }

    printf("reqs=%d matched=%d missed=%d param_sum=%llu chk=%014llx\n",
           total_reqs, matched, missed,
           (unsigned long long)param_sum,
           (unsigned long long)chk);
    return 0;
}
