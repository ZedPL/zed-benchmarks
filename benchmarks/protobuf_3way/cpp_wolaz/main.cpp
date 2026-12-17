#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "bench.wolaz.hpp"
#include "bench_common.hpp"

namespace {

using namespace pb3way_bench;

struct StaticData {
  std::vector<uint8_t> auth_blob;
  std::vector<uint8_t> extra_blob;
  std::vector<uint8_t> map_blob;
  std::vector<int64_t> deltas;
  std::vector<uint32_t> samples;
  std::vector<int64_t> metrics;
  std::string map_keys[12];

  StaticData()
      : auth_blob(make_blob(32, 19, 7)),
        extra_blob(make_blob(64, 29, 13)),
        map_blob(make_blob(96, 41, 5)),
        deltas(512),
        samples(512),
        metrics(32) {
    for (int i = 0; i < 512; ++i) {
      if (i % 4 == 0) deltas[i] = static_cast<int64_t>(i) * 3 + 1;
      else if (i % 4 == 1) deltas[i] = static_cast<int64_t>(i) * 97 + 128;
      else if (i % 4 == 2) deltas[i] = static_cast<int64_t>(i) * 4099 + 16384;
      else deltas[i] = static_cast<int64_t>(i % 120) + 1;
      samples[i] = static_cast<uint32_t>(((i * 131 + 17) % 65521) + 1);
    }
    for (int i = 0; i < 32; ++i) metrics[i] = static_cast<int64_t>((i + 1) * 37);
    for (int i = 0; i < 12; ++i) map_keys[i] = map_key(i);
  }
};

const StaticData& sdata() {
  static StaticData d;
  return d;
}

inline wolaz::string_view as_sv(const std::vector<uint8_t>& v) {
  return wolaz::string_view{reinterpret_cast<const char*>(v.data()), v.size()};
}

// ---- Wolaz Encoders (zero heap allocation) ----

size_t encode_telemetry(char* buf, size_t cap,
                        pb3way::encode::TelemetryFlat::encoder_context& ctx) {
  auto res = wolaz::internal_encode<pb3way::encode::TelemetryFlat>(
      wolaz::span<char>{buf, cap}, ctx,
      [](pb3way::encode::TelemetryFlat& e) {
        e.timestamp_ns(1734400000123456789ULL);
        e.seq_id(987654321LL);
        e.vehicle_id(4207U);
        e.lat_microdeg(40301234LL);
        e.lon_microdeg(-111748912LL);
        e.alt_mm(1384500LL);
        e.status_flags(0x0A55F00DU);
        e.crc_seed(0x13579BDFU);
        e.sensor_mask(0x0123456789ABCDEFULL);
        e.speed_mps(25.5);
        e.heading_deg(180.25);
        e.accel_x(-1.25);
        e.accel_y(0.5);
        e.gnss_fix(true);
        e.emergency_brake(false);
        e.frame_id("lidar_front_center_01");
        e.firmware_ver("v4.12.8-rc2");
      });
  return res.has_value() ? *res : 0U;
}

size_t encode_packed(char* buf, size_t cap,
                     pb3way::encode::PackedVarints::encoder_context& ctx) {
  const auto& d = sdata();
  auto res = wolaz::internal_encode<pb3way::encode::PackedVarints>(
      wolaz::span<char>{buf, cap}, ctx,
      [&d](pb3way::encode::PackedVarints& e) {
        e.deltas(wolaz::span<const int64_t>{d.deltas.data(), d.deltas.size()});
        e.samples(wolaz::span<const uint32_t>{d.samples.data(), d.samples.size()});
        e.batch_id(77001ULL);
      });
  return res.has_value() ? *res : 0U;
}

size_t encode_tree(char* buf, size_t cap,
                   pb3way::encode::DeepNestedTree::encoder_context& ctx) {
  auto res = wolaz::internal_encode<pb3way::encode::DeepNestedTree>(
      wolaz::span<char>{buf, cap}, ctx,
      [](pb3way::encode::DeepNestedTree& e) {
        e.tree_id(550055ULL);
        for (int b = 0; b < 2; ++b) {
          e.branches_add([b](pb3way::encode::TreeNodeL2& l2) {
            l2.id(static_cast<uint32_t>(200 + b));
            for (int c = 0; c < 2; ++c) {
              l2.children_add([b, c](pb3way::encode::TreeNodeL3& l3) {
                l3.id(static_cast<uint32_t>(300 + b * 2 + c));
                for (int d = 0; d < 2; ++d) {
                  l3.children_add([b, c, d](pb3way::encode::TreeNodeL4& l4) {
                    l4.id(static_cast<uint32_t>(400 + b * 4 + c * 2 + d));
                    for (int k = 0; k < 2; ++k) {
                      l4.children_add([b, c, d, k](pb3way::encode::TreeNodeL5& l5) {
                        uint32_t lid = static_cast<uint32_t>(500 + b * 8 + c * 4 + d * 2 + k);
                        l5.id(lid);
                        int64_t w = 50 + b * 8 + c * 4 + d * 2;
                        l5.weight(k == 0 ? -w : w);
                        if (k == 0) l5.num(10000 + static_cast<int64_t>(lid));
                        else l5.tag("leaf_node");
                      });
                    }
                    if (d == 0) l4.code(static_cast<uint32_t>(700 + b * 4 + c * 2 + d));
                    else l4.score(12.5);
                  });
                }
                if (c == 0) l3.delta(-(1000 + b * 17 + c));
                else l3.active(true);
              });
            }
            if (b == 0) l2.hash(0x2468ACE0U);
            else l2.label("branch_right");
          });
        }
        e.kind_name("scene_graph_v5");
      });
  return res.has_value() ? *res : 0U;
}

size_t encode_wide(char* buf, size_t cap,
                   pb3way::encode::WideSelectiveRoute::encoder_context& ctx) {
  const auto& d = sdata();
  auto res = wolaz::internal_encode<pb3way::encode::WideSelectiveRoute>(
      wolaz::span<char>{buf, cap}, ctx,
      [&d](pb3way::encode::WideSelectiveRoute& e) {
        e.route_id(90012345ULL);
        e.tenant("acme-automotive-fleet");
        e.region("us-west-2-edge");
        e.created_ns(1734400099000000ULL);
        e.trace_hi(112233445566LL);
        e.trace_lo(665544332211LL);
        e.skew_us(-425LL);
        e.ipv4_src(0x0A000102U);
        e.ipv4_dst(0x0A000205U);
        e.session_key(0x1122334455667788ULL);
        e.cpu_load(0.75);
        e.mem_load(0.5);
        e.net_mbps(125.5);
        e.tls_enabled(true);
        e.retry_allowed(true);
        e.user_agent("zed-edge-router/3.4 (linux-x86_64)");
        e.auth_token(as_sv(d.auth_blob));
        e.metrics(wolaz::span<const int64_t>{d.metrics.data(), d.metrics.size()});
        e.path_prefix("/v2/telemetry/ingest/batch");
        e.host_header("ingest.edge.example.internal");
        e.bytes_in(81920ULL);
        e.bytes_out(4096ULL);
        e.latency_budget_us(1500LL);
        e.extra_blob(as_sv(d.extra_blob));
        e.priority(7U);
        e.cluster_tag("prod-west-shard-04");
      });
  return res.has_value() ? *res : 0U;
}

size_t encode_map(char* buf, size_t cap,
                  pb3way::encode::MapAndStrings::encoder_context& ctx) {
  const auto& d = sdata();
  static constexpr wolaz::string_view tags[6] = {
      "telemetry", "protobuf", "zero-alloc", "embedded", "automotive", "realtime"};
  auto res = wolaz::internal_encode<pb3way::encode::MapAndStrings>(
      wolaz::span<char>{buf, cap}, ctx,
      [&d](pb3way::encode::MapAndStrings& e) {
        e.doc_id(884422ULL);
        for (int i = 0; i < 12; ++i) {
          e.counters_put(d.map_keys[i], 100LL + static_cast<int64_t>(i) * 103LL);
        }
        e.title("Autonomous Fleet Sensor Fusion Report");
        e.summary("High-frequency telemetry digest covering lidar, radar, and IMU fusion frames.");
        for (int i = 0; i < 6; ++i) e.tags_add(tags[i]);
        e.raw_blob(as_sv(d.map_blob));
      });
  return res.has_value() ? *res : 0U;
}

// ---- Wolaz Decoders + Checksums (zero heap allocation) ----

int64_t decode_telemetry(const char* data, size_t len) {
  auto r = wolaz::decode<pb3way::decode::TelemetryFlat>(wolaz::span<const char>{data, len});
  if (!r.has_value()) return -1;
  const auto& m = *r;
  int64_t h = 0;
  h = chk_mix_u64(h, m.timestamp_ns.value_or(0ULL));
  h = chk_mix(h, m.seq_id.value_or(0LL));
  h = chk_mix(h, static_cast<int64_t>(m.vehicle_id.value_or(0U)));
  h = chk_mix(h, m.lat_microdeg.value_or(0LL));
  h = chk_mix(h, m.lon_microdeg.value_or(0LL));
  h = chk_mix(h, m.alt_mm.value_or(0LL));
  h = chk_mix(h, static_cast<int64_t>(m.status_flags.value_or(0U)));
  h = chk_mix(h, static_cast<int64_t>(m.crc_seed.value_or(0U)));
  h = chk_mix_u64(h, m.sensor_mask.value_or(0ULL));
  h = chk_mix_double(h, m.speed_mps.value_or(0.0));
  h = chk_mix_double(h, m.heading_deg.value_or(0.0));
  h = chk_mix_double(h, m.accel_x.value_or(0.0));
  h = chk_mix_double(h, m.accel_y.value_or(0.0));
  h = chk_mix(h, m.gnss_fix.value_or(false) ? 1 : 0);
  h = chk_mix(h, m.emergency_brake.value_or(false) ? 1 : 0);
  auto fid = m.frame_id.value_or(wolaz::string_view{});
  auto fw = m.firmware_ver.value_or(wolaz::string_view{});
  h = chk_mix(h, chk_hash_bytes(fid.data(), fid.size()));
  h = chk_mix(h, chk_hash_bytes(fw.data(), fw.size()));
  return h;
}

int64_t decode_packed(const char* data, size_t len) {
  auto r = wolaz::decode<pb3way::decode::PackedVarints>(wolaz::span<const char>{data, len});
  if (!r.has_value()) return -1;
  const auto& m = *r;
  int64_t h = chk_mix_u64(0, m.batch_id.value_or(0ULL));
  int64_t dsum = 0;
  int64_t dcnt = 0;
  for (const auto v : m.deltas) {
    dsum += v;
    ++dcnt;
  }
  int64_t ssum = 0;
  int64_t scnt = 0;
  for (const auto v : m.samples) {
    ssum += static_cast<int64_t>(v);
    ++scnt;
  }
  h = chk_mix(h, dcnt);
  h = chk_mix(h, dsum);
  h = chk_mix(h, scnt);
  h = chk_mix(h, ssum);
  return h;
}

int64_t decode_tree(const char* data, size_t len) {
  auto r = wolaz::decode<pb3way::decode::DeepNestedTree>(wolaz::span<const char>{data, len});
  if (!r.has_value()) return -1;
  const auto& m = *r;
  int64_t h = chk_mix_u64(0, m.tree_id.value_or(0ULL));
  if (m.root_kind_case == pb3way::decode::DeepNestedTree::root_kind::kind_id && m.kind_id.has_value()) {
    h = chk_mix(h, static_cast<int64_t>(*m.kind_id));
  } else if (m.root_kind_case == pb3way::decode::DeepNestedTree::root_kind::kind_name && m.kind_name.has_value()) {
    auto s = *m.kind_name;
    h = chk_mix(h, chk_hash_bytes(s.data(), s.size()));
  }
  for (const auto& l2_lazy : m.branches) {
    auto l2r = l2_lazy.get();
    if (!l2r.has_value()) return -1;
    const auto& l2 = *l2r;
    h = chk_mix(h, static_cast<int64_t>(l2.id.value_or(0U)));
    if (l2.meta_case == pb3way::decode::TreeNodeL2::meta::hash && l2.hash.has_value()) {
      h = chk_mix(h, static_cast<int64_t>(*l2.hash));
    } else if (l2.meta_case == pb3way::decode::TreeNodeL2::meta::label && l2.label.has_value()) {
      auto s = *l2.label;
      h = chk_mix(h, chk_hash_bytes(s.data(), s.size()));
    }
    for (const auto& l3_lazy : l2.children) {
      auto l3r = l3_lazy.get();
      if (!l3r.has_value()) return -1;
      const auto& l3 = *l3r;
      h = chk_mix(h, static_cast<int64_t>(l3.id.value_or(0U)));
      if (l3.meta_case == pb3way::decode::TreeNodeL3::meta::delta && l3.delta.has_value()) {
        h = chk_mix(h, *l3.delta);
      } else if (l3.meta_case == pb3way::decode::TreeNodeL3::meta::active && l3.active.has_value()) {
        h = chk_mix(h, *l3.active ? 1 : 0);
      }
      for (const auto& l4_lazy : l3.children) {
        auto l4r = l4_lazy.get();
        if (!l4r.has_value()) return -1;
        const auto& l4 = *l4r;
        h = chk_mix(h, static_cast<int64_t>(l4.id.value_or(0U)));
        if (l4.meta_case == pb3way::decode::TreeNodeL4::meta::code && l4.code.has_value()) {
          h = chk_mix(h, static_cast<int64_t>(*l4.code));
        } else if (l4.meta_case == pb3way::decode::TreeNodeL4::meta::score && l4.score.has_value()) {
          h = chk_mix_double(h, *l4.score);
        }
        for (const auto& l5_lazy : l4.children) {
          auto l5r = l5_lazy.get();
          if (!l5r.has_value()) return -1;
          const auto& l5 = *l5r;
          h = chk_mix(h, static_cast<int64_t>(l5.id.value_or(0U)));
          h = chk_mix(h, l5.weight.value_or(0LL));
          if (l5.payload_case == pb3way::decode::TreeNodeL5::payload::num && l5.num.has_value()) {
            h = chk_mix(h, *l5.num);
          } else if (l5.payload_case == pb3way::decode::TreeNodeL5::payload::tag && l5.tag.has_value()) {
            auto s = *l5.tag;
            h = chk_mix(h, chk_hash_bytes(s.data(), s.size()));
          }
        }
      }
    }
  }
  return h;
}

int64_t decode_wide_selective(const char* data, size_t len) {
  auto r = wolaz::decode<pb3way::decode::WideSelectiveRoute>(wolaz::span<const char>{data, len});
  if (!r.has_value()) return -1;
  const auto& m = *r;
  int64_t sum = 0;
  for (const auto v : m.metrics) sum += v;
  int64_t h = 0;
  h = chk_mix_u64(h, m.route_id.value_or(0ULL));
  h = chk_mix(h, static_cast<int64_t>(m.priority.value_or(0U)));
  h = chk_mix(h, sum);
  return h;
}

int64_t decode_map(const char* data, size_t len) {
  auto r = wolaz::decode<pb3way::decode::MapAndStrings>(wolaz::span<const char>{data, len});
  if (!r.has_value()) return -1;
  const auto& m = *r;
  int64_t h = chk_mix_u64(0, m.doc_id.value_or(0ULL));
  int64_t map_sum = 0;
  int64_t map_cnt = 0;
  for (const auto& entry_lazy : m.counters) {
    auto er = entry_lazy.get();
    if (!er.has_value()) return -1;
    const auto& entry = *er;
    auto k = entry.key.value_or(wolaz::string_view{});
    int64_t kh = chk_hash_bytes(k.data(), k.size());
    int64_t eh = chk_mix(kh, entry.value.value_or(0LL));
    map_sum = (map_sum + eh) % CHK_MOD;
    ++map_cnt;
  }
  h = chk_mix(h, map_cnt);
  h = chk_mix(h, map_sum);
  auto title = m.title.value_or(wolaz::string_view{});
  auto summary = m.summary.value_or(wolaz::string_view{});
  h = chk_mix(h, chk_hash_bytes(title.data(), title.size()));
  h = chk_mix(h, chk_hash_bytes(summary.data(), summary.size()));
  int64_t tcnt = 0;
  for (const auto& t : m.tags) {
    (void)t;
    ++tcnt;
  }
  h = chk_mix(h, tcnt);
  for (const auto& t : m.tags) {
    h = chk_mix(h, chk_hash_bytes(t.data(), t.size()));
  }
  auto blob = m.raw_blob.value_or(wolaz::string_view{});
  h = chk_mix(h, chk_hash_bytes(blob.data(), blob.size()));
  return h;
}

template <typename EncCtx, typename EncFn, typename DecFn>
void bench_workload(const char* name, EncFn enc, DecFn dec, int iters, PmuCounter& pmu) {
  std::vector<char> buf(16384);
  EncCtx warm_ctx{};
  size_t wlen = enc(buf.data(), buf.size(), warm_ctx);
  int64_t expected_chk = dec(buf.data(), wlen);

  // 1. Wolaz Cold Serialize (fresh encoder_context each op)
  {
    int64_t sink = 0;
    for (int i = 0; i < 64; ++i) {
      EncCtx cold{};
      size_t n = enc(buf.data(), buf.size(), cold);
      sink += static_cast<int64_t>(static_cast<uint8_t>(buf[0])) + static_cast<int64_t>(n);
    }
    alloc_reset_and_start();
    pmu.start();
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
      EncCtx cold{};
      size_t n = enc(buf.data(), buf.size(), cold);
      sink += static_cast<int64_t>(static_cast<uint8_t>(buf[0])) + static_cast<int64_t>(n);
    }
    auto t1 = std::chrono::steady_clock::now();
    uint64_t insns = pmu.stop();
    AllocStats st = alloc_stop();
    double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
    double mib = (static_cast<double>(wlen) * 1e9) / (ns * 1024.0 * 1024.0);
    if (sink < 0) std::fprintf(stderr, "sink=%lld\n", static_cast<long long>(sink));
    print_row({"wolaz_cold", name, "serialize", wlen, expected_chk, ns, mib,
               static_cast<double>(insns) / iters,
               static_cast<double>(st.allocs) / iters,
               static_cast<double>(st.bytes) / iters});
  }

  // 2. Wolaz Warm Serialize (reused encoder_context)
  {
    int64_t sink = 0;
    for (int i = 0; i < 64; ++i) {
      size_t n = enc(buf.data(), buf.size(), warm_ctx);
      sink += static_cast<int64_t>(static_cast<uint8_t>(buf[0])) + static_cast<int64_t>(n);
    }
    alloc_reset_and_start();
    pmu.start();
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
      size_t n = enc(buf.data(), buf.size(), warm_ctx);
      sink += static_cast<int64_t>(static_cast<uint8_t>(buf[0])) + static_cast<int64_t>(n);
    }
    auto t1 = std::chrono::steady_clock::now();
    uint64_t insns = pmu.stop();
    AllocStats st = alloc_stop();
    double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
    double mib = (static_cast<double>(wlen) * 1e9) / (ns * 1024.0 * 1024.0);
    if (sink < 0) std::fprintf(stderr, "sink=%lld\n", static_cast<long long>(sink));
    print_row({"wolaz_warm", name, "serialize", wlen, expected_chk, ns, mib,
               static_cast<double>(insns) / iters,
               static_cast<double>(st.allocs) / iters,
               static_cast<double>(st.bytes) / iters});
  }

  // 3. Wolaz Deserialize
  {
    int64_t last_chk = 0;
    for (int i = 0; i < 64; ++i) last_chk = dec(buf.data(), wlen);
    alloc_reset_and_start();
    pmu.start();
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) last_chk = dec(buf.data(), wlen);
    auto t1 = std::chrono::steady_clock::now();
    uint64_t insns = pmu.stop();
    AllocStats st = alloc_stop();
    double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
    double mib = (static_cast<double>(wlen) * 1e9) / (ns * 1024.0 * 1024.0);
    print_row({"wolaz", name, "deserialize", wlen, last_chk, ns, mib,
               static_cast<double>(insns) / iters,
               static_cast<double>(st.allocs) / iters,
               static_cast<double>(st.bytes) / iters});
  }
}

template <typename EncCtx, typename EncFn, typename DecFn>
bool dump_one(const std::string& dir, const char* name, EncFn enc, DecFn dec) {
  std::vector<char> buf(16384);
  EncCtx ctx{};
  size_t n = enc(buf.data(), buf.size(), ctx);
  if (n == 0) return false;
  std::string path = dir + "/" + name + ".bin";
  if (!write_wire_file(path, reinterpret_cast<const uint8_t*>(buf.data()), n)) return false;
  int64_t chk = dec(buf.data(), n);
  std::printf("DUMP\twolaz\t%s\t%zu\t%lld\n", name, n, static_cast<long long>(chk));
  return true;
}

template <typename EncCtx, typename EncFn, typename DecFn>
bool verify_one(const std::string& dir, const char* name, EncFn enc, DecFn dec) {
  std::vector<char> ref_buf(16384);
  EncCtx ctx{};
  size_t rn = enc(ref_buf.data(), ref_buf.size(), ctx);
  int64_t expected = dec(ref_buf.data(), rn);
  std::vector<uint8_t> raw;
  std::string path = dir + "/" + name + ".bin";
  if (!read_wire_file(path, raw)) {
    std::fprintf(stderr, "ERROR: cannot read %s\n", path.c_str());
    return false;
  }
  int64_t got = dec(reinterpret_cast<const char*>(raw.data()), raw.size());
  bool ok = (got == expected);
  std::printf("VERIFY\twolaz\t%s\t%zu\t%lld\t%lld\t%s\n", name, raw.size(),
              static_cast<long long>(got), static_cast<long long>(expected),
              ok ? "PASS" : "FAIL");
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  (void)sdata();

  if (argc >= 3 && std::strcmp(argv[1], "--dump-wire") == 0) {
    std::string dir = argv[2];
    bool ok = dump_one<pb3way::encode::TelemetryFlat::encoder_context>(dir, "telemetry_flat", encode_telemetry, decode_telemetry) &&
              dump_one<pb3way::encode::PackedVarints::encoder_context>(dir, "packed_varints", encode_packed, decode_packed) &&
              dump_one<pb3way::encode::DeepNestedTree::encoder_context>(dir, "deep_nested_tree", encode_tree, decode_tree) &&
              dump_one<pb3way::encode::WideSelectiveRoute::encoder_context>(dir, "wide_selective_route", encode_wide, decode_wide_selective) &&
              dump_one<pb3way::encode::MapAndStrings::encoder_context>(dir, "map_and_strings", encode_map, decode_map);
    return ok ? 0 : 1;
  }

  if (argc >= 3 && std::strcmp(argv[1], "--verify-wire") == 0) {
    std::string dir = argv[2];
    bool ok = verify_one<pb3way::encode::TelemetryFlat::encoder_context>(dir, "telemetry_flat", encode_telemetry, decode_telemetry) &&
              verify_one<pb3way::encode::PackedVarints::encoder_context>(dir, "packed_varints", encode_packed, decode_packed) &&
              verify_one<pb3way::encode::DeepNestedTree::encoder_context>(dir, "deep_nested_tree", encode_tree, decode_tree) &&
              verify_one<pb3way::encode::WideSelectiveRoute::encoder_context>(dir, "wide_selective_route", encode_wide, decode_wide_selective) &&
              verify_one<pb3way::encode::MapAndStrings::encoder_context>(dir, "map_and_strings", encode_map, decode_map);
    return ok ? 0 : 1;
  }

  int iters = 20000;
  if (argc >= 2) {
    int parsed = std::atoi(argv[1]);
    if (parsed > 0) iters = parsed;
  }

  PmuCounter pmu;
  bench_workload<pb3way::encode::TelemetryFlat::encoder_context>("telemetry_flat", encode_telemetry, decode_telemetry, iters, pmu);
  bench_workload<pb3way::encode::PackedVarints::encoder_context>("packed_varints", encode_packed, decode_packed, iters / 4, pmu);
  bench_workload<pb3way::encode::DeepNestedTree::encoder_context>("deep_nested_tree", encode_tree, decode_tree, iters / 4, pmu);
  bench_workload<pb3way::encode::WideSelectiveRoute::encoder_context>("wide_selective_route", encode_wide, decode_wide_selective, iters, pmu);
  bench_workload<pb3way::encode::MapAndStrings::encoder_context>("map_and_strings", encode_map, decode_map, iters / 2, pmu);

  return 0;
}
