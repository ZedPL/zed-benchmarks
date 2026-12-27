/*
 * Streaming Multi-Stage Codec Pipeline (LZ4 + Varint/Protobuf) Shootout — C11 -O3 -march=native
 * Implements BOTH naive intermediate-buffer C11 and hand-fused streaming C11 with identical
 * wire format, predicate filter, and statistical aggregate checksum as Zed, plus Linux Core-0
 * hardware-PMU (perf_event_open) retired instructions, cycles, and heap allocation tracking.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <linux/perf_event.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

typedef struct {
  int64_t id;
  int64_t metric;
  int64_t flags;
} ProtoRecord;

typedef struct {
  int64_t count;
  int64_t sum;
  int64_t min_v;
  int64_t max_v;
} AggStats;

static size_t g_alloc_bytes = 0;

static void *tracked_malloc(size_t n) {
  g_alloc_bytes += n;
  return malloc(n);
}

static size_t push_varint(uint8_t *dst, uint64_t v) {
  size_t k = 0;
  while (v >= 128) {
    dst[k++] = (uint8_t)((v & 127U) | 128U);
    v >>= 7;
  }
  dst[k++] = (uint8_t)v;
  return k;
}

static size_t decode_varint(const uint8_t *buf, size_t len, size_t pos, int64_t *out) {
  uint64_t val = 0;
  unsigned shift = 0;
  while (pos < len && shift <= 56) {
    uint8_t b = buf[pos++];
    val |= ((uint64_t)(b & 127U)) << shift;
    if (b < 128U) {
      *out = (int64_t)val;
      return pos;
    }
    shift += 7;
  }
  *out = 0;
  return len;
}

static uint8_t *encode_proto_records(int64_t n, size_t *out_len) {
  size_t cap = (size_t)n * 32 + 64;
  uint8_t *buf = (uint8_t *)malloc(cap);
  size_t pos = 0;
  for (int64_t i = 0; i < n; i++) {
    int64_t lane = i % 8;
    int64_t rec_id = 1000 + lane * 17 + (i / 8) % 4;
    int64_t metric = 64 + lane * 45 + (i % 3) * 19;
    int64_t flags = (lane % 2 == 0) ? 1 : 2;
    buf[pos++] = 8;
    pos += push_varint(buf + pos, (uint64_t)rec_id);
    buf[pos++] = 16;
    pos += push_varint(buf + pos, (uint64_t)metric);
    buf[pos++] = 24;
    pos += push_varint(buf + pos, (uint64_t)flags);
  }
  *out_len = pos;
  return buf;
}

static uint8_t *lz4_encode_frame(const uint8_t *raw, size_t n, size_t *out_len) {
  uint8_t *out = (uint8_t *)malloc(n + (n / 64 + 4) * 4 + 16);
  size_t p = 0;
  out[p++] = 'L';
  out[p++] = 'Z';
  out[p++] = '4';
  out[p++] = '1';
  out[p++] = (uint8_t)(n & 255U);
  out[p++] = (uint8_t)((n >> 8) & 255U);
  out[p++] = (uint8_t)((n >> 16) & 255U);
  out[p++] = (uint8_t)((n >> 24) & 255U);
  if (n > 0) {
    uint8_t lit_nib = (n >= 15) ? 15 : (uint8_t)n;
    out[p++] = (uint8_t)(lit_nib << 4);
    if (n >= 15) {
      size_t rem = n - 15;
      while (rem >= 255) {
        out[p++] = 255;
        rem -= 255;
      }
      out[p++] = (uint8_t)rem;
    }
    memcpy(out + p, raw, n);
    p += n;
  }
  *out_len = p;
  return out;
}

static uint8_t *lz4_decode_frame(const uint8_t *frame, size_t flen, size_t *out_len) {
  if (flen < 8 || frame[0] != 'L' || frame[1] != 'Z' || frame[2] != '4' || frame[3] != '1') {
    *out_len = 0;
    return NULL;
  }
  size_t raw_len = (size_t)frame[4] | ((size_t)frame[5] << 8) | ((size_t)frame[6] << 16) |
                   ((size_t)frame[7] << 24);
  uint8_t *out = (uint8_t *)tracked_malloc(raw_len + 1);
  size_t pos = 8;
  size_t op = 0;
  while (pos < flen && op < raw_len) {
    uint8_t tok = frame[pos++];
    size_t lit_len = (size_t)(tok >> 4);
    if (lit_len == 15) {
      uint8_t eb = 255;
      while (eb == 255 && pos < flen) {
        eb = frame[pos++];
        lit_len += eb;
      }
    }
    if (pos + lit_len > flen || op + lit_len > raw_len) {
      free(out);
      *out_len = 0;
      return NULL;
    }
    memcpy(out + op, frame + pos, lit_len);
    pos += lit_len;
    op += lit_len;
    if (pos >= flen || op >= raw_len) break;
    if (pos + 2 > flen) {
      free(out);
      *out_len = 0;
      return NULL;
    }
    size_t off = (size_t)frame[pos] | ((size_t)frame[pos + 1] << 8);
    pos += 2;
    size_t ml = (size_t)(tok & 15U);
    if (ml == 15) {
      uint8_t eb = 255;
      while (eb == 255 && pos < flen) {
        eb = frame[pos++];
        ml += eb;
      }
    }
    ml += 4;
    if (off == 0 || off > op) {
      free(out);
      *out_len = 0;
      return NULL;
    }
    for (size_t j = 0; j < ml && op < raw_len; j++) {
      out[op] = out[op - off];
      op++;
    }
  }
  *out_len = op;
  return out;
}

static int64_t agg_checksum(AggStats s) {
  if (s.count == 0) return 0;
  return s.count * 1000003LL + s.sum + s.min_v * 31LL + s.max_v * 17LL;
}

/* Naive C11: materializes decompressed bytes + decoded ProtoRecord[] + filtered ProtoRecord[]. */
static int64_t c11_naive_pipeline(const uint8_t *frame, size_t flen, int64_t n) {
  size_t raw_len = 0;
  uint8_t *raw = lz4_decode_frame(frame, flen, &raw_len);
  ProtoRecord *decoded = (ProtoRecord *)tracked_malloc((size_t)n * sizeof(ProtoRecord));
  size_t pos = 0;
  size_t dcnt = 0;
  while (pos < raw_len) {
    int64_t id = 0, metric = 0, flags = 0;
    pos = decode_varint(raw, raw_len, pos + 1, &id);
    pos = decode_varint(raw, raw_len, pos + 1, &metric);
    pos = decode_varint(raw, raw_len, pos + 1, &flags);
    decoded[dcnt++] = (ProtoRecord){id, metric, flags};
  }
  ProtoRecord *kept = (ProtoRecord *)tracked_malloc(dcnt * sizeof(ProtoRecord));
  size_t kcnt = 0;
  for (size_t i = 0; i < dcnt; i++) {
    if ((decoded[i].flags & 3) == 1 && decoded[i].metric >= 128) {
      kept[kcnt++] = decoded[i];
    }
  }
  AggStats st = {0, 0, INT32_MAX, -INT32_MAX};
  for (size_t i = 0; i < kcnt; i++) {
    st.count++;
    st.sum += kept[i].metric + kept[i].id;
    if (kept[i].metric < st.min_v) st.min_v = kept[i].metric;
    if (kept[i].metric > st.max_v) st.max_v = kept[i].metric;
  }
  free(kept);
  free(decoded);
  free(raw);
  return agg_checksum(st);
}

/* Hand-fused C11: zero intermediate ProtoRecord[] decode/filter buffers. */
static int64_t c11_fused_pipeline(const uint8_t *frame, size_t flen) {
  size_t raw_len = 0;
  uint8_t *raw = lz4_decode_frame(frame, flen, &raw_len);
  AggStats st = {0, 0, INT32_MAX, -INT32_MAX};
  size_t pos = 0;
  while (pos < raw_len) {
    int64_t id = 0, metric = 0, flags = 0;
    pos = decode_varint(raw, raw_len, pos + 1, &id);
    pos = decode_varint(raw, raw_len, pos + 1, &metric);
    pos = decode_varint(raw, raw_len, pos + 1, &flags);
    if ((flags & 3) == 1 && metric >= 128) {
      st.count++;
      st.sum += metric + id;
      if (metric < st.min_v) st.min_v = metric;
      if (metric > st.max_v) st.max_v = metric;
    }
  }
  free(raw);
  return agg_checksum(st);
}

static int open_pmu(uint64_t cfg) {
  struct perf_event_attr pe;
  memset(&pe, 0, sizeof(pe));
  pe.type = PERF_TYPE_HARDWARE;
  pe.size = sizeof(pe);
  pe.config = cfg;
  pe.disabled = 1;
  pe.exclude_kernel = 1;
  pe.exclude_hv = 1;
  return (int)syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0);
}

static void run_measure(const char *label, int fused, int64_t n) {
  size_t raw_len = 0, frame_len = 0;
  uint8_t *raw = encode_proto_records(n, &raw_len);
  uint8_t *frame = lz4_encode_frame(raw, raw_len, &frame_len);
  int fd_ins = open_pmu(PERF_COUNT_HW_INSTRUCTIONS);
  int fd_cyc = open_pmu(PERF_COUNT_HW_CPU_CYCLES);
  uint64_t best_ins = UINT64_MAX, best_cyc = 0;
  size_t last_bytes = 0;
  int64_t chk = 0;
  for (int r = 0; r < 5; r++) {
    g_alloc_bytes = 0;
    if (fd_ins >= 0) {
      ioctl(fd_ins, PERF_EVENT_IOC_RESET, 0);
      ioctl(fd_ins, PERF_EVENT_IOC_ENABLE, 0);
    }
    if (fd_cyc >= 0) {
      ioctl(fd_cyc, PERF_EVENT_IOC_RESET, 0);
      ioctl(fd_cyc, PERF_EVENT_IOC_ENABLE, 0);
    }
    chk = fused ? c11_fused_pipeline(frame, frame_len) : c11_naive_pipeline(frame, frame_len, n);
    if (fd_ins >= 0) ioctl(fd_ins, PERF_EVENT_IOC_DISABLE, 0);
    if (fd_cyc >= 0) ioctl(fd_cyc, PERF_EVENT_IOC_DISABLE, 0);
    uint64_t ins = 0, cyc = 0;
    if (fd_ins >= 0 && read(fd_ins, &ins, sizeof(ins)) == (ssize_t)sizeof(ins) && ins < best_ins) {
      best_ins = ins;
      if (fd_cyc >= 0 && read(fd_cyc, &cyc, sizeof(cyc)) == (ssize_t)sizeof(cyc)) best_cyc = cyc;
    }
    last_bytes = g_alloc_bytes;
  }
  if (fd_ins >= 0) close(fd_ins);
  if (fd_cyc >= 0) close(fd_cyc);
  printf("{\"impl\":\"%s\",\"n\":%lld,\"checksum\":%lld,"
         "\"pmu_insns\":%llu,\"pmu_cycles\":%llu,\"heap_bytes\":%zu}\n",
         label, (long long)n, (long long)chk, (unsigned long long)best_ins,
         (unsigned long long)best_cyc, last_bytes);
  free(frame);
  free(raw);
}

int main(int argc, char **argv) {
  if (argc > 1 && strcmp(argv[1], "--pmu") == 0) {
    run_measure("c11_naive_O3", 0, 32);
    run_measure("c11_naive_O3", 0, 256);
    run_measure("c11_fused_O3", 1, 32);
    run_measure("c11_fused_O3", 1, 256);
    return 0;
  }
  int64_t n = 256;
  if (argc > 1) {
    long long parsed = strtoll(argv[1], NULL, 10);
    if (parsed >= 1 && parsed <= 1048576) {
      n = (int64_t)parsed;
    }
  }
  size_t raw_len = 0, frame_len = 0;
  uint8_t *raw = encode_proto_records(n, &raw_len);
  uint8_t *frame = lz4_encode_frame(raw, raw_len, &frame_len);
  int64_t s_chk = c11_naive_pipeline(frame, frame_len, n);
  int64_t f_chk = c11_fused_pipeline(frame, frame_len);
  free(frame);
  free(raw);
  printf("n=%lld staged=%lld fused=%lld\n", (long long)n, (long long)s_chk, (long long)f_chk);
  return (s_chk == f_chk && s_chk > 0) ? 0 : 1;
}
