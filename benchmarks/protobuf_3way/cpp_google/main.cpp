#include <google/protobuf/arena.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "bench.pb.h"
#include "bench_common.hpp"

namespace {

using namespace pb3way;
using namespace pb3way_bench;

// ---- Deterministic message builders ----

void populate_telemetry(TelemetryFlat* m) {
  m->set_timestamp_ns(1734400000123456789ULL);
  m->set_seq_id(987654321LL);
  m->set_vehicle_id(4207U);
  m->set_lat_microdeg(40301234LL);
  m->set_lon_microdeg(-111748912LL);
  m->set_alt_mm(1384500LL);
  m->set_status_flags(0x0A55F00DU);
  m->set_crc_seed(0x13579BDFU);
  m->set_sensor_mask(0x0123456789ABCDEFULL);
  m->set_speed_mps(25.5);
  m->set_heading_deg(180.25);
  m->set_accel_x(-1.25);
  m->set_accel_y(0.5);
  m->set_gnss_fix(true);
  m->set_emergency_brake(false);
  m->set_frame_id("lidar_front_center_01");
  m->set_firmware_ver("v4.12.8-rc2");
}

void populate_packed(PackedVarints* m) {
  m->set_batch_id(77001ULL);
  for (int i = 0; i < 512; ++i) {
    int64_t d = 0;
    if (i % 4 == 0) d = static_cast<int64_t>(i) * 3 + 1;
    else if (i % 4 == 1) d = static_cast<int64_t>(i) * 97 + 128;
    else if (i % 4 == 2) d = static_cast<int64_t>(i) * 4099 + 16384;
    else d = static_cast<int64_t>(i % 120) + 1;
    m->add_deltas(d);
  }
  for (int i = 0; i < 512; ++i) {
    uint32_t s = static_cast<uint32_t>(((i * 131 + 17) % 65521) + 1);
    m->add_samples(s);
  }
}

void populate_tree(DeepNestedTree* m) {
  m->set_tree_id(550055ULL);
  m->set_kind_name("scene_graph_v5");
  for (int b = 0; b < 2; ++b) {
    TreeNodeL2* l2 = m->add_branches();
    l2->set_id(static_cast<uint32_t>(200 + b));
    if (b == 0) l2->set_hash(0x2468ACE0U);
    else l2->set_label("branch_right");
    for (int c = 0; c < 2; ++c) {
      TreeNodeL3* l3 = l2->add_children();
      l3->set_id(static_cast<uint32_t>(300 + b * 2 + c));
      if (c == 0) l3->set_delta(-(1000 + b * 17 + c));
      else l3->set_active(true);
      for (int d = 0; d < 2; ++d) {
        TreeNodeL4* l4 = l3->add_children();
        l4->set_id(static_cast<uint32_t>(400 + b * 4 + c * 2 + d));
        if (d == 0) l4->set_code(static_cast<uint32_t>(700 + b * 4 + c * 2 + d));
        else l4->set_score(12.5);
        for (int e = 0; e < 2; ++e) {
          TreeNodeL5* l5 = l4->add_children();
          uint32_t lid = static_cast<uint32_t>(500 + b * 8 + c * 4 + d * 2 + e);
          l5->set_id(lid);
          int64_t w = 50 + b * 8 + c * 4 + d * 2;
          l5->set_weight(e == 0 ? -w : w);
          if (e == 0) l5->set_num(10000 + static_cast<int64_t>(lid));
          else l5->set_tag("leaf_node");
        }
      }
    }
  }
}

void populate_wide(WideSelectiveRoute* m) {
  m->set_route_id(90012345ULL);
  m->set_tenant("acme-automotive-fleet");
  m->set_region("us-west-2-edge");
  m->set_created_ns(1734400099000000ULL);
  m->set_trace_hi(112233445566LL);
  m->set_trace_lo(665544332211LL);
  m->set_skew_us(-425LL);
  m->set_ipv4_src(0x0A000102U);
  m->set_ipv4_dst(0x0A000205U);
  m->set_session_key(0x1122334455667788ULL);
  m->set_cpu_load(0.75);
  m->set_mem_load(0.5);
  m->set_net_mbps(125.5);
  m->set_tls_enabled(true);
  m->set_retry_allowed(true);
  m->set_user_agent("zed-edge-router/3.4 (linux-x86_64)");
  auto auth = make_blob(32, 19, 7);
  m->set_auth_token(auth.data(), auth.size());
  for (int i = 0; i < 32; ++i) m->add_metrics(static_cast<int64_t>((i + 1) * 37));
  m->set_path_prefix("/v2/telemetry/ingest/batch");
  m->set_host_header("ingest.edge.example.internal");
  m->set_bytes_in(81920ULL);
  m->set_bytes_out(4096ULL);
  m->set_latency_budget_us(1500LL);
  auto extra = make_blob(64, 29, 13);
  m->set_extra_blob(extra.data(), extra.size());
  m->set_priority(7U);
  m->set_cluster_tag("prod-west-shard-04");
}

void populate_map(MapAndStrings* m) {
  m->set_doc_id(884422ULL);
  auto* mp = m->mutable_counters();
  for (int i = 0; i < 12; ++i) {
    (*mp)[map_key(i)] = 100LL + static_cast<int64_t>(i) * 103LL;
  }
  m->set_title("Autonomous Fleet Sensor Fusion Report");
  m->set_summary("High-frequency telemetry digest covering lidar, radar, and IMU fusion frames.");
  const char* tags[6] = {"telemetry", "protobuf", "zero-alloc",
                         "embedded", "automotive", "realtime"};
  for (const char* t : tags) m->add_tags(t);
  auto blob = make_blob(96, 41, 5);
  m->set_raw_blob(blob.data(), blob.size());
}

// ---- Deterministic checksum evaluators ----

int64_t checksum_telemetry(const TelemetryFlat& m) {
  int64_t h = 0;
  h = chk_mix_u64(h, m.timestamp_ns());
  h = chk_mix(h, m.seq_id());
  h = chk_mix(h, static_cast<int64_t>(m.vehicle_id()));
  h = chk_mix(h, m.lat_microdeg());
  h = chk_mix(h, m.lon_microdeg());
  h = chk_mix(h, m.alt_mm());
  h = chk_mix(h, static_cast<int64_t>(m.status_flags()));
  h = chk_mix(h, static_cast<int64_t>(m.crc_seed()));
  h = chk_mix_u64(h, m.sensor_mask());
  h = chk_mix_double(h, m.speed_mps());
  h = chk_mix_double(h, m.heading_deg());
  h = chk_mix_double(h, m.accel_x());
  h = chk_mix_double(h, m.accel_y());
  h = chk_mix(h, m.gnss_fix() ? 1 : 0);
  h = chk_mix(h, m.emergency_brake() ? 1 : 0);
  h = chk_mix(h, chk_hash_bytes(m.frame_id().data(), m.frame_id().size()));
  h = chk_mix(h, chk_hash_bytes(m.firmware_ver().data(), m.firmware_ver().size()));
  return h;
}

int64_t checksum_packed(const PackedVarints& m) {
  int64_t h = chk_mix_u64(0, m.batch_id());
  int64_t dsum = 0;
  for (int i = 0; i < m.deltas_size(); ++i) dsum += m.deltas(i);
  int64_t ssum = 0;
  for (int i = 0; i < m.samples_size(); ++i) ssum += static_cast<int64_t>(m.samples(i));
  h = chk_mix(h, m.deltas_size());
  h = chk_mix(h, dsum);
  h = chk_mix(h, m.samples_size());
  h = chk_mix(h, ssum);
  return h;
}

int64_t checksum_tree(const DeepNestedTree& m) {
  int64_t h = chk_mix_u64(0, m.tree_id());
  if (m.root_kind_case() == DeepNestedTree::kKindId) {
    h = chk_mix(h, static_cast<int64_t>(m.kind_id()));
  } else if (m.root_kind_case() == DeepNestedTree::kKindName) {
    h = chk_mix(h, chk_hash_bytes(m.kind_name().data(), m.kind_name().size()));
  }
  for (const auto& l2 : m.branches()) {
    h = chk_mix(h, static_cast<int64_t>(l2.id()));
    if (l2.meta_case() == TreeNodeL2::kHash) h = chk_mix(h, static_cast<int64_t>(l2.hash()));
    else if (l2.meta_case() == TreeNodeL2::kLabel)
      h = chk_mix(h, chk_hash_bytes(l2.label().data(), l2.label().size()));
    for (const auto& l3 : l2.children()) {
      h = chk_mix(h, static_cast<int64_t>(l3.id()));
      if (l3.meta_case() == TreeNodeL3::kDelta) h = chk_mix(h, l3.delta());
      else if (l3.meta_case() == TreeNodeL3::kActive) h = chk_mix(h, l3.active() ? 1 : 0);
      for (const auto& l4 : l3.children()) {
        h = chk_mix(h, static_cast<int64_t>(l4.id()));
        if (l4.meta_case() == TreeNodeL4::kCode) h = chk_mix(h, static_cast<int64_t>(l4.code()));
        else if (l4.meta_case() == TreeNodeL4::kScore) h = chk_mix_double(h, l4.score());
        for (const auto& l5 : l4.children()) {
          h = chk_mix(h, static_cast<int64_t>(l5.id()));
          h = chk_mix(h, l5.weight());
          if (l5.payload_case() == TreeNodeL5::kNum) h = chk_mix(h, l5.num());
          else if (l5.payload_case() == TreeNodeL5::kTag)
            h = chk_mix(h, chk_hash_bytes(l5.tag().data(), l5.tag().size()));
        }
      }
    }
  }
  return h;
}

int64_t checksum_wide_selective(const WideSelectiveRoute& m) {
  int64_t sum = 0;
  for (int i = 0; i < m.metrics_size(); ++i) sum += m.metrics(i);
  int64_t h = 0;
  h = chk_mix_u64(h, m.route_id());
  h = chk_mix(h, static_cast<int64_t>(m.priority()));
  h = chk_mix(h, sum);
  return h;
}

int64_t checksum_map(const MapAndStrings& m) {
  int64_t h = chk_mix_u64(0, m.doc_id());
  int64_t map_sum = 0;
  int64_t map_cnt = 0;
  for (const auto& kv : m.counters()) {
    int64_t kh = chk_hash_bytes(kv.first.data(), kv.first.size());
    int64_t eh = chk_mix(kh, kv.second);
    map_sum = (map_sum + eh) % CHK_MOD;
    ++map_cnt;
  }
  h = chk_mix(h, map_cnt);
  h = chk_mix(h, map_sum);
  h = chk_mix(h, chk_hash_bytes(m.title().data(), m.title().size()));
  h = chk_mix(h, chk_hash_bytes(m.summary().data(), m.summary().size()));
  h = chk_mix(h, m.tags_size());
  for (const auto& t : m.tags()) h = chk_mix(h, chk_hash_bytes(t.data(), t.size()));
  h = chk_mix(h, chk_hash_bytes(m.raw_blob().data(), m.raw_blob().size()));
  return h;
}

template <typename Msg, typename PopFn, typename ChkFn>
void bench_workload(const char* name, PopFn pop, ChkFn chk, int iters,
                    PmuCounter& pmu) {
  Msg src;
  pop(&src);
  std::string wire;
  src.SerializeToString(&wire);
  const size_t wlen = wire.size();
  const int64_t expected_chk = chk(src);

  std::vector<uint8_t> out_buf(wlen + 64);

  // 1. StockHeap Serialize
  {
    int64_t sink = 0;
    for (int i = 0; i < 64; ++i) {
      Msg m;
      pop(&m);
      m.SerializeToArray(out_buf.data(), static_cast<int>(wlen));
      sink += out_buf[0];
    }
    alloc_reset_and_start();
    pmu.start();
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
      Msg m;
      pop(&m);
      size_t sz = m.ByteSizeLong();
      m.SerializeToArray(out_buf.data(), static_cast<int>(sz));
      sink += static_cast<int64_t>(out_buf[0]);
    }
    auto t1 = std::chrono::steady_clock::now();
    uint64_t insns = pmu.stop();
    AllocStats st = alloc_stop();
    double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
    double mib = (static_cast<double>(wlen) * 1e9) / (ns * 1024.0 * 1024.0);
    if (sink < 0) std::fprintf(stderr, "sink=%lld\n", static_cast<long long>(sink));
    print_row({"google_heap", name, "serialize", wlen, expected_chk, ns, mib,
               static_cast<double>(insns) / iters,
               static_cast<double>(st.allocs) / iters,
               static_cast<double>(st.bytes) / iters});
  }

  // 2. StockHeap Deserialize
  {
    int64_t last_chk = 0;
    for (int i = 0; i < 64; ++i) {
      Msg m;
      m.ParseFromArray(wire.data(), static_cast<int>(wlen));
      last_chk = chk(m);
    }
    alloc_reset_and_start();
    pmu.start();
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
      Msg m;
      m.ParseFromArray(wire.data(), static_cast<int>(wlen));
      last_chk = chk(m);
    }
    auto t1 = std::chrono::steady_clock::now();
    uint64_t insns = pmu.stop();
    AllocStats st = alloc_stop();
    double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
    double mib = (static_cast<double>(wlen) * 1e9) / (ns * 1024.0 * 1024.0);
    print_row({"google_heap", name, "deserialize", wlen, last_chk, ns, mib,
               static_cast<double>(insns) / iters,
               static_cast<double>(st.allocs) / iters,
               static_cast<double>(st.bytes) / iters});
  }

  // 3. StockArena Serialize (pre-backed 64 KiB arena buffer reused per op)
  {
    std::vector<char> arena_buf(65536);
    int64_t sink = 0;
    for (int i = 0; i < 64; ++i) {
      google::protobuf::ArenaOptions opts;
      opts.initial_block = arena_buf.data();
      opts.initial_block_size = arena_buf.size();
      google::protobuf::Arena arena(opts);
      Msg* m = google::protobuf::Arena::CreateMessage<Msg>(&arena);
      pop(m);
      m->SerializeToArray(out_buf.data(), static_cast<int>(wlen));
      sink += out_buf[0];
    }
    alloc_reset_and_start();
    pmu.start();
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
      google::protobuf::ArenaOptions opts;
      opts.initial_block = arena_buf.data();
      opts.initial_block_size = arena_buf.size();
      google::protobuf::Arena arena(opts);
      Msg* m = google::protobuf::Arena::CreateMessage<Msg>(&arena);
      pop(m);
      size_t sz = m->ByteSizeLong();
      m->SerializeToArray(out_buf.data(), static_cast<int>(sz));
      sink += static_cast<int64_t>(out_buf[0]);
    }
    auto t1 = std::chrono::steady_clock::now();
    uint64_t insns = pmu.stop();
    AllocStats st = alloc_stop();
    double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
    double mib = (static_cast<double>(wlen) * 1e9) / (ns * 1024.0 * 1024.0);
    if (sink < 0) std::fprintf(stderr, "sink=%lld\n", static_cast<long long>(sink));
    print_row({"google_arena", name, "serialize", wlen, expected_chk, ns, mib,
               static_cast<double>(insns) / iters,
               static_cast<double>(st.allocs) / iters,
               static_cast<double>(st.bytes) / iters});
  }

  // 4. StockArena Deserialize
  {
    std::vector<char> arena_buf(65536);
    int64_t last_chk = 0;
    for (int i = 0; i < 64; ++i) {
      google::protobuf::ArenaOptions opts;
      opts.initial_block = arena_buf.data();
      opts.initial_block_size = arena_buf.size();
      google::protobuf::Arena arena(opts);
      Msg* m = google::protobuf::Arena::CreateMessage<Msg>(&arena);
      m->ParseFromArray(wire.data(), static_cast<int>(wlen));
      last_chk = chk(*m);
    }
    alloc_reset_and_start();
    pmu.start();
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
      google::protobuf::ArenaOptions opts;
      opts.initial_block = arena_buf.data();
      opts.initial_block_size = arena_buf.size();
      google::protobuf::Arena arena(opts);
      Msg* m = google::protobuf::Arena::CreateMessage<Msg>(&arena);
      m->ParseFromArray(wire.data(), static_cast<int>(wlen));
      last_chk = chk(*m);
    }
    auto t1 = std::chrono::steady_clock::now();
    uint64_t insns = pmu.stop();
    AllocStats st = alloc_stop();
    double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
    double mib = (static_cast<double>(wlen) * 1e9) / (ns * 1024.0 * 1024.0);
    print_row({"google_arena", name, "deserialize", wlen, last_chk, ns, mib,
               static_cast<double>(insns) / iters,
               static_cast<double>(st.allocs) / iters,
               static_cast<double>(st.bytes) / iters});
  }
}

template <typename Msg, typename PopFn, typename ChkFn>
bool dump_one(const std::string& dir, const char* name, PopFn pop, ChkFn chk) {
  Msg m;
  pop(&m);
  std::string wire;
  if (!m.SerializeToString(&wire)) return false;
  std::string path = dir + "/" + name + ".bin";
  if (!write_wire_file(path, reinterpret_cast<const uint8_t*>(wire.data()), wire.size())) {
    return false;
  }
  std::printf("DUMP\tgoogle\t%s\t%zu\t%lld\n", name, wire.size(),
              static_cast<long long>(chk(m)));
  return true;
}

template <typename Msg, typename PopFn, typename ChkFn>
bool verify_one(const std::string& dir, const char* name, PopFn pop, ChkFn chk) {
  Msg ref;
  pop(&ref);
  int64_t expected = chk(ref);
  std::vector<uint8_t> raw;
  std::string path = dir + "/" + name + ".bin";
  if (!read_wire_file(path, raw)) {
    std::fprintf(stderr, "ERROR: cannot read %s\n", path.c_str());
    return false;
  }
  Msg dec;
  if (!dec.ParseFromArray(raw.data(), static_cast<int>(raw.size()))) {
    std::fprintf(stderr, "ERROR: google parse failed for %s\n", path.c_str());
    return false;
  }
  int64_t got = chk(dec);
  bool ok = (got == expected);
  std::printf("VERIFY\tgoogle\t%s\t%zu\t%lld\t%lld\t%s\n", name, raw.size(),
              static_cast<long long>(got), static_cast<long long>(expected),
              ok ? "PASS" : "FAIL");
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  GOOGLE_PROTOBUF_VERIFY_VERSION;

  if (argc >= 3 && std::strcmp(argv[1], "--dump-wire") == 0) {
    std::string dir = argv[2];
    bool ok = dump_one<TelemetryFlat>(dir, "telemetry_flat", populate_telemetry, checksum_telemetry) &&
              dump_one<PackedVarints>(dir, "packed_varints", populate_packed, checksum_packed) &&
              dump_one<DeepNestedTree>(dir, "deep_nested_tree", populate_tree, checksum_tree) &&
              dump_one<WideSelectiveRoute>(dir, "wide_selective_route", populate_wide, checksum_wide_selective) &&
              dump_one<MapAndStrings>(dir, "map_and_strings", populate_map, checksum_map);
    google::protobuf::ShutdownProtobufLibrary();
    return ok ? 0 : 1;
  }

  if (argc >= 3 && std::strcmp(argv[1], "--verify-wire") == 0) {
    std::string dir = argv[2];
    bool ok = verify_one<TelemetryFlat>(dir, "telemetry_flat", populate_telemetry, checksum_telemetry) &&
              verify_one<PackedVarints>(dir, "packed_varints", populate_packed, checksum_packed) &&
              verify_one<DeepNestedTree>(dir, "deep_nested_tree", populate_tree, checksum_tree) &&
              verify_one<WideSelectiveRoute>(dir, "wide_selective_route", populate_wide, checksum_wide_selective) &&
              verify_one<MapAndStrings>(dir, "map_and_strings", populate_map, checksum_map);
    google::protobuf::ShutdownProtobufLibrary();
    return ok ? 0 : 1;
  }

  int iters = 20000;
  if (argc >= 2) {
    int parsed = std::atoi(argv[1]);
    if (parsed > 0) iters = parsed;
  }

  PmuCounter pmu;
  bench_workload<TelemetryFlat>("telemetry_flat", populate_telemetry, checksum_telemetry, iters, pmu);
  bench_workload<PackedVarints>("packed_varints", populate_packed, checksum_packed, iters / 4, pmu);
  bench_workload<DeepNestedTree>("deep_nested_tree", populate_tree, checksum_tree, iters / 4, pmu);
  bench_workload<WideSelectiveRoute>("wide_selective_route", populate_wide, checksum_wide_selective, iters, pmu);
  bench_workload<MapAndStrings>("map_and_strings", populate_map, checksum_map, iters / 2, pmu);

  google::protobuf::ShutdownProtobufLibrary();
  return 0;
}
