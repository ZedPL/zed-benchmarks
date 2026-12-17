# 4-Way Protobuf Serialization & Deserialization Benchmark Suite

Rigorous, reproducible 4-way Protobuf benchmark suite comparing:

1. **Google C/C++ Protobuf (`protoc 3.21.12` / `libprotobuf`, `g++ -O3 -march=native`)** —
   both `StockHeap` (`ParseFromArray` / `SerializeToArray`) and `StockArena`
   (`google::protobuf::Arena`).
2. **Wolaz Protobuf (`v1.0.2`, `a025df3`, `g++ -O3 -march=native`)** — built from
   upstream `https://github.com/woven-by-toyota/wolaz-protobuf` (`protoc-gen-wolaz` +
   `runtime/src/wolaz.cpp`), measuring both `cold` (fresh `encoder_context`) and `warm`
   (reused `encoder_context`) serialize paths, plus lazy decode (`0.00 B/op` heap).
3. **Rust `buffa` (`v0.9.2`, `54a5a07`, `RUSTFLAGS="-C target-cpu=native"`, `features = ["std", "fast-utf8"]`)** —
   built from upstream `https://github.com/anthropics/buffa` (`opt-level = 3`,
   `lto = "fat"`, `codegen-units = 1`, `panic = "abort"`, `strip = "symbols"`,
   `json`/`text`/`reflect` disabled), measuring `buffa_owned` (`Message::encode` /
   `decode_from_slice`), `buffa_view` (`ViewEncode::encode_with_cache` / `decode_view`),
   and `buffa_lazy` (`LazyMessageView::decode_lazy`).
4. **Zed (`zedc build --opt release --strip`)** — Wave P6 pure-Zed single-pass
   scalar-cursor reverse-buffer encoder (`wire_enc.zed`, `tree_enc.zed`) and zero-alloc
   decoder (`wire.zed`, `workloads.zed`, `workloads_wide.zed`, `workloads_map.zed`,
   `tree_workload.zed`) using pure-leaf bounded `i64`-unboxed domain types (`Byte`,
   `Pos`, `M31`, `U32`, `U62`, `I60`, `I62`, `ByteBuf`), Perceus `RC=1` in-place
   mutation (`0.00 B/op` heap across all 10/10 operations), and branchless Mersenne
   `2^31 - 1` checksum reduction.

## Shared Proto3 Workloads (`schema/bench.proto`)

| # | Workload | Wire Bytes | Shared Checksum | Characteristics |
|---|----------|-----------:|----------------:|-----------------|
| 1 | `telemetry_flat` | 129 | `1858438902` | Flat sensor frame: varint, `sint64`, `fixed32`, `fixed64`, `double`, `bool`, UTF-8 |
| 2 | `packed_varints` | 2509 | `2029532451` | 512 packed `int64` + 512 packed `uint32` varints (exposes Wolaz 2-pass `count_packed`) |
| 3 | `deep_nested_tree` | 394 | `2118477131` | 5-level binary tree (31 nested submessages + `oneof`s; stresses `LEN` framing) |
| 4 | `wide_selective_route` | 420 | `1724868095` | 26 fields; consumer reads only `route_id`, `priority`, and `metrics` sum |
| 5 | `map_and_strings` | 404 | `553560104` | 12 `map<string, int64>` entries + UTF-8 strings + repeated tags + `bytes` |

## Cross-Implementation Wire Interop & 4-Way Parity

- **60/60 Cross-Implementation Wire Interop PASS**: Every encoder (`google`, `wolaz`,
  `buffa`, `zed`) verified by all 3 other decoders across all 5 workloads (`12`
  directions × `5` workloads = `60/60` PASS; `bench_buffa --verify-wire` asserts
  `owned`, `view`, and `lazy` decoders all match the expected checksum).
- **4-Way Zed Parity PASS (`ZED_RT_ASSERT_UNIQUE=1`)**: `zed/kernel_parity.zed`
  produces identical combined checksum `1462395538` across `--interp`, `--opt off`,
  `--opt release`, and stripped AOT ELF (`310,832` bytes `< 1 MB`).
- **Core-0 PMU `1x -> 8x` Scaling PASS**: `packed_encode_linear` (`5.07x`),
  `packed_decode_linear` (`7.26x`), `selective_skip_const` (`1.00x`), with both
  fail-closed negative controls (`neg_quadratic_pmu`, `neg_alloc_pmu`) rejecting as
  expected (`REJECTED_FAIL_CLOSED`).
- **Stripped ELF Sizes**:
  - `bench_wolaz`: `105,120` bytes (statically linked to `wolaz.o`)
  - `bench_google`: `193,000` bytes (dynamically linked to `libprotobuf.so`)
  - `bench_zed`: `420,672` bytes (`< 1 MB`, `0` compiler symbols)
  - `bench_buffa`: `605,408` bytes (`< 1 MB`, static Rust LTO+strip, `json`/`text`/`reflect` off)
  - `interop_zed`: `906,872` bytes (`< 1 MB`, `0` compiler symbols)
  - `zed_kernel_parity`: `310,832` bytes (`< 1 MB`, `0` compiler symbols)

## Pinned Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1 taskset -c 0`, 20k Base Iters)

### Serialize (`RetiredInstructions/op`, `ns/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz Warm | Buffa Owned | Buffa View | Zed (Wave P6) |
|----------|-------------|--------------|------------|-------------|------------|---------------|
| `telemetry_flat` | `1,959` / `387 ns` / `108 B` | `2,181` / `550 ns` / `44 B` | `619` / `287 ns` / `0 B` | `1,216` / `278 ns` / `32 B` | `880` / `43.5 ns` / `0 B` | `9,610` / `2,026 ns` / `0 B` |
| `packed_varints` | `82,088` / `13,042 ns` / `24,544 B` | `80,903` / `13,099 ns` / `0 B` | `25,900` / `3,573 ns` / `0 B` | `52,572` / `9,510 ns` / `6,144 B` | `33,576` / `5,419 ns` / `0 B` | `175,110` / `26,400 ns` / `0 B` |
| `deep_nested_tree` | `28,185` / `7,415 ns` / `2,704 B` | `19,150` / `4,668 ns` / `0 B` | `3,785` / `1,065 ns` / `0 B` | `12,387` / `2,603 ns` / `2,258 B` | `5,639` / `1,088 ns` / `0 B` | `34,244` / `5,960 ns` / `0 B` |
| `wide_selective_route` | `11,091` / `2,478 ns` / `1,820 B` | `10,044` / `2,133 ns` / `556 B` | `2,043` / `564 ns` / `0 B` | `4,149` / `928 ns` / `493 B` | `2,464` / `427 ns` / `0 B` | `30,975` / `5,658 ns` / `0 B` |
| `map_and_strings` | `29,235` / `8,957 ns` / `1,946 B` | `26,967` / `7,945 ns` / `522 B` | `1,997` / `524 ns` / `0 B` | `15,677` / `4,079 ns` / `1,071 B` | `1,975` / `301 ns` / `0 B` | `42,824` / `7,262 ns` / `0 B` |

### Deserialize (`RetiredInstructions/op`, `ns/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz (Lazy) | Buffa Owned | Buffa View | Buffa Lazy | Zed (Wave P6) |
|----------|-------------|--------------|--------------|-------------|------------|------------|---------------|
| `telemetry_flat` | `3,229` / `909 ns` / `95 B` | `3,454` / `924 ns` / `31 B` | `3,126` / `879 ns` / `0 B` | `2,635` / `889 ns` / `32 B` | `2,134` / `771 ns` / `0 B` | `2,100` / `859 ns` / `0 B` | `76,093` / `17,148 ns` / `0 B` |
| `packed_varints` | `43,699` / `8,047 ns` / `24,544 B` | `42,515` / `9,473 ns` / `0 B` | `98,265` / `20,277 ns` / `0 B` | `32,473` / `5,379 ns` / `14,396 B` | `35,652` / `5,877 ns` / `6,144 B` | `35,663` / `6,111 ns` / `6,144 B` | `98,020` / `15,585 ns` / `0 B` |
| `deep_nested_tree` | `32,387` / `8,299 ns` / `2,704 B` | `23,360` / `5,878 ns` / `0 B` | `16,196` / `3,382 ns` / `0 B` | `18,748` / `4,735 ns` / `4,194 B` | `17,234` / `3,782 ns` / `3,136 B` | `16,496` / `4,546 ns` / `960 B` | `225,786` / `51,003 ns` / `0 B` |
| `wide_selective_route` | `9,337` / `2,326 ns` / `1,521 B` | `8,300` / `2,153 ns` / `257 B` | `6,472` / `1,263 ns` / `0 B` | `5,709` / `1,358 ns` / `725 B` | `3,780` / `656 ns` / `256 B` | `3,677` / `660 ns` / `256 B` | `21,999` / `4,494 ns` / `0 B` |
| `map_and_strings` | `25,061` / `8,986 ns` / `1,637 B` | `22,689` / `7,093 ns` / `213 B` | `14,311` / `4,528 ns` / `0 B` | `16,723` / `5,450 ns` / `1,559 B` | `10,654` / `3,690 ns` / `864 B` | `10,523` / `3,645 ns` / `864 B` | `122,261` / `26,405 ns` / `0 B` |

![4-Way Protobuf Benchmark Chart](charts/protobuf_3way.svg)

## Architectural Analysis

- **Google C/C++ Protobuf**: `StockHeap` incurs heavy per-message heap traffic (`70`
  allocations / `2,704 B` on `deep_nested_tree`; `19` allocations / `24,544 B` on
  `packed_varints`). `StockArena` eliminates repeated-field and submessage heap allocs
  (`0 B` on `packed_varints` and `deep_nested_tree`).
- **Wolaz Protobuf**: Achieves `0.00 B/op` heap across all 5 workloads and leads
  serialization on 4 of 5 workloads (`telemetry_flat`, `packed_varints`,
  `deep_nested_tree`, `wide_selective_route`). On `packed_varints` deserialization,
  Wolaz's two-pass `count_packed` scan executes `98,265` retired instructions — which
  **Zed Wave P6 (`98,020`)** and all three `buffa` modes (`32,473`–`35,663`) beat.
- **Rust `buffa` (`v0.9.2`)**: Leads **4 of 5 deserialize workloads** in retired
  instructions (`telemetry_flat` `2,100`/`2,134` at `0.00 B/op`, `packed_varints`
  `32,473`, `wide_selective_route` `3,677`, `map_and_strings` `10,523`) and edges out
  Wolaz on `map_and_strings` serialize (`1,975` vs `1,997` at `0.00 B/op`). `buffa_view`
  borrows `&str` and `&[u8]` directly from the wire buffer (`0.00 B/op` on
  `telemetry_flat`), while `buffa_lazy` defers nested submessages on `deep_nested_tree`,
  cutting heap traffic by `69.4%` (`3,136 B -> 960 B`) and landing within `1.8%` of
  Wolaz's instruction count (`16,496` vs `16,196`).
- **Zed (Wave P6 Unboxed Pure-Leaf Overhaul)**: Pure-leaf bounded `i64`-unboxed domains,
  scalar-cursor reverse encoding, and Perceus `RC=1` in-place mutation deliver
  `0.00 B/op` heap across all 10/10 operations and a `420.7 KB` stripped ELF, beating
  Wolaz on `packed_varints` decode (`98,020` vs `98,265`) while remaining constrained by
  compiler codegen gaps tracked in the Wave P6 disassembly report.

## Reproducing

```bash
ZEDC=/path/to/zedc benchmarks/protobuf_3way/build_and_run.sh
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 "$ZEDC" bench --require-pmu --dot-assign \
  benchmarks/protobuf_3way/zed/pmu_scaling.zed
```

## Post-Wave `#64` Hotness Leaf-Inlining Refresh (`zedc 83cb0a68a039`, Core-0 PMU)

Re-measured with `ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 taskset -c 0` (`bench_zed` stripped ELF `478,696 B < 1 MB`, `0.00 B/op` heap across all 10/10 ops, `5.01` IPC):

| Workload | Op | Wave P6 Insns/op | Post-`#64` Insns/op | Speedup | Post-`#64` Throughput |
| :--- | :--- | ---: | ---: | ---: | ---: |
| `telemetry_flat` | serialize | `9,610` | `7,860` | **`1.22x`** | `64.47 MB/s` |
| `telemetry_flat` | deserialize | `76,093` | `32,738` | **`2.32x`** | `11.98 MB/s` |
| `packed_varints` | serialize | `175,110` | `152,250` | **`1.15x`** | `78.79 MB/s` |
| `packed_varints` | deserialize | `98,020` | `83,061` | **`1.18x`** | `148.20 MB/s` (`1.18x` faster than Wolaz) |
| `deep_nested_tree` | serialize | `34,244` | `35,761` | `0.96x` | `37.71 MB/s` |
| `deep_nested_tree` | deserialize | `225,786` | `37,752` | **`5.98x`** | `45.06 MB/s` |
| `wide_selective_route` | serialize | `30,975` | `31,129` | `1.00x` | `43.76 MB/s` |
| `wide_selective_route` | deserialize | `21,999` | `8,200` | **`2.68x`** | `194.47 MB/s` (beats Google Heap & Arena) |
| `map_and_strings` | serialize | `42,824` | `43,762` | `0.98x` | `32.31 MB/s` |
| `map_and_strings` | deserialize | `122,261` | `33,071` | **`3.70x`** | `51.00 MB/s` |
