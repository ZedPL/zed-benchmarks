#ifndef PB3WAY_BENCH_COMMON_HPP
#define PB3WAY_BENCH_COMMON_HPP

#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <new>
#include <string>
#include <vector>

namespace pb3way_bench {

// Shared 31-bit Mersenne prime checksum constants (zero signed 64-bit overflow).
constexpr int64_t CHK_MOD = 2147483647LL;
constexpr int64_t CHK_MUL = 16777619LL;

inline int64_t chk_mix(int64_t acc, int64_t val) {
  int64_t v = val % CHK_MOD;
  if (v < 0) v += CHK_MOD;
  return (acc * CHK_MUL + v + 31LL) % CHK_MOD;
}

inline int64_t chk_mix_u64(int64_t acc, uint64_t val) {
  int64_t lo = static_cast<int64_t>(val & 0xFFFFFFFFULL);
  int64_t hi = static_cast<int64_t>((val >> 32) & 0xFFFFFFFFULL);
  return chk_mix(chk_mix(acc, lo), hi);
}

inline int64_t chk_mix_double(int64_t acc, double val) {
  uint64_t bits = 0;
  std::memcpy(&bits, &val, sizeof(bits));
  return chk_mix_u64(acc, bits);
}

inline int64_t chk_hash_bytes(const void* data, size_t len) {
  const auto* p = static_cast<const uint8_t*>(data);
  int64_t h = 2166136261LL % CHK_MOD;
  for (size_t i = 0; i < len; ++i) {
    h = (h * CHK_MUL + static_cast<int64_t>(p[i]) + 1LL) % CHK_MOD;
  }
  return h;
}

// Deterministic double values (exact dyadic IEEE-754 floats).
inline double bits_to_double(uint64_t bits) {
  double d = 0.0;
  std::memcpy(&d, &bits, sizeof(d));
  return d;
}

// Exact global heap allocation tracking via operator new override.
struct AllocStats {
  uint64_t allocs = 0;
  uint64_t bytes = 0;
};

inline std::atomic<bool> g_track_allocs{false};
inline std::atomic<uint64_t> g_alloc_count{0};
inline std::atomic<uint64_t> g_alloc_bytes{0};

inline void alloc_reset_and_start() {
  g_alloc_count.store(0, std::memory_order_relaxed);
  g_alloc_bytes.store(0, std::memory_order_relaxed);
  g_track_allocs.store(true, std::memory_order_release);
}

inline AllocStats alloc_stop() {
  g_track_allocs.store(false, std::memory_order_release);
  return {g_alloc_count.load(std::memory_order_relaxed),
          g_alloc_bytes.load(std::memory_order_relaxed)};
}

// Hardware PMU retired-instruction counter via perf_event_open.
class PmuCounter {
 public:
  PmuCounter() {
    struct perf_event_attr pe {};
    pe.type = PERF_TYPE_HARDWARE;
    pe.size = sizeof(pe);
    pe.config = PERF_COUNT_HW_INSTRUCTIONS;
    pe.disabled = 1;
    pe.exclude_kernel = 1;
    pe.exclude_hv = 1;
    fd_ = static_cast<int>(syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0));
    const char* req = std::getenv("ZED_BENCH_REQUIRE_PMU");
    if (fd_ < 0 && req && std::strcmp(req, "1") == 0) {
      std::fprintf(stderr, "FATAL: perf_event_open failed with ZED_BENCH_REQUIRE_PMU=1\n");
      std::exit(2);
    }
  }
  ~PmuCounter() {
    if (fd_ >= 0) close(fd_);
  }
  bool ok() const { return fd_ >= 0; }
  void start() {
    if (fd_ >= 0) {
      ioctl(fd_, PERF_EVENT_IOC_RESET, 0);
      ioctl(fd_, PERF_EVENT_IOC_ENABLE, 0);
    }
  }
  uint64_t stop() {
    uint64_t count = 0;
    if (fd_ >= 0) {
      ioctl(fd_, PERF_EVENT_IOC_DISABLE, 0);
      if (read(fd_, &count, sizeof(count)) != static_cast<ssize_t>(sizeof(count))) {
        count = 0;
      }
    }
    return count;
  }

 private:
  int fd_ = -1;
};

struct BenchRow {
  const char* impl;
  const char* workload;
  const char* op;
  size_t wire_bytes;
  int64_t checksum;
  double ns_per_op;
  double mib_per_sec;
  double insns_per_op;
  double allocs_per_op;
  double heap_bytes_per_op;
};

inline void print_row(const BenchRow& r) {
  std::printf(
      "ROW\t%s\t%s\t%s\t%zu\t%lld\t%.2f\t%.2f\t%.1f\t%.2f\t%.2f\n",
      r.impl, r.workload, r.op, r.wire_bytes,
      static_cast<long long>(r.checksum),
      r.ns_per_op, r.mib_per_sec, r.insns_per_op,
      r.allocs_per_op, r.heap_bytes_per_op);
}

inline bool write_wire_file(const std::string& path, const uint8_t* data, size_t len) {
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(len));
  return out.good();
}

inline bool read_wire_file(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) return false;
  std::streamsize sz = in.tellg();
  if (sz < 0) return false;
  in.seekg(0, std::ios::beg);
  out.resize(static_cast<size_t>(sz));
  if (sz > 0) {
    in.read(reinterpret_cast<char*>(out.data()), sz);
  }
  return in.good();
}

inline std::vector<uint8_t> make_blob(size_t n, uint32_t mul, uint32_t add) {
  std::vector<uint8_t> b(n);
  for (size_t i = 0; i < n; ++i) {
    b[i] = static_cast<uint8_t>((i * mul + add) & 0xFFU);
  }
  return b;
}

inline std::string map_key(int i) {
  char buf[8];
  std::snprintf(buf, sizeof(buf), "k%02d", i);
  return std::string(buf);
}

}  // namespace pb3way_bench

// Global operator new overrides for exact heap allocation telemetry.
void* operator new(std::size_t sz) {
  if (pb3way_bench::g_track_allocs.load(std::memory_order_relaxed)) {
    pb3way_bench::g_alloc_count.fetch_add(1, std::memory_order_relaxed);
    pb3way_bench::g_alloc_bytes.fetch_add(sz, std::memory_order_relaxed);
  }
  void* p = std::malloc(sz == 0 ? 1 : sz);
  if (!p) throw std::bad_alloc();
  return p;
}

void* operator new[](std::size_t sz) {
  return ::operator new(sz);
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

#endif  // PB3WAY_BENCH_COMMON_HPP
