# 3-Way Protobuf Serialization & Deserialization Benchmark Suite

Rigorous, reproducible 3-way Protobuf benchmark suite comparing:

1. **Google C/C++ Protobuf (`protoc 3.21.12` / `libprotobuf`, `g++ -O3 -march=native`)** —
   both `StockHeap` (`ParseFromArray` / `SerializeToArray`) and `StockArena`
   (`google::protobuf::Arena`).
2. **Wolaz Protobuf (`v1.0.2`, `a025df3`, `g++ -O3 -march=native`)** — built from
   upstream `https://github.com/woven-by-toyota/wolaz-protobuf` (`protoc-gen-wolaz` +
   `runtime/src/wolaz.cpp`), measuring both `cold` (fresh `encoder_context`) and `warm`
   (reused `encoder_context`) serialize paths, plus lazy decode (`0.00 B/op` heap).
3. **Zed (`zedc build --opt release --strip`)** — Wave P6 pure-Zed single-pass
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

- **30/30 Cross-Implementation Wire Interop PASS**: Zed wire decoded identically by
  Google C++ (5/5) and Wolaz (5/5); Google wire decoded identically by Zed (5/5) and
  Wolaz (5/5); Wolaz wire decoded identically by Zed (5/5) and Google C++ (5/5).
- **4-Way Zed Parity PASS (`ZED_RT_ASSERT_UNIQUE=1`)**: `zed/kernel_parity.zed`
  produces identical combined checksum `1462395538` across `--interp`, `--opt off`,
  `--opt release`, and stripped AOT ELF (`310,832` bytes `< 1 MB`).
- **Core-0 PMU `1x -> 8x` Scaling PASS**: `packed_encode_linear` (`5.07x`),
  `packed_decode_linear` (`7.26x`), `selective_skip_const` (`1.00x`), with both
  fail-closed negative controls (`neg_quadratic_pmu`, `neg_alloc_pmu`) rejecting as
  expected (`REJECTED_FAIL_CLOSED`).
- **Stripped ELF Sizes**:
  - `bench_google`: `251,616` bytes (dynamically linked to `libprotobuf.so`)
  - `bench_wolaz`: `119,224` bytes (statically linked to `wolaz.o`)
  - `bench_zed`: `420,672` bytes (`< 1 MB`, `0` compiler symbols; `-49.4%` vs Wave P5)
  - `interop_zed`: `906,872` bytes (`< 1 MB`, `0` compiler symbols)
  - `zed_kernel_parity`: `310,832` bytes (`< 1 MB`, `0` compiler symbols)

## Wave P6 Unboxed Pure-Leaf Overhaul — Before vs. After (Zed Core-0 PMU, 20k Base Iters)

| Workload | Op | Before P6 (`ns/op` / `insns` / `heap`) | After P6 (`ns/op` / `insns` / `heap`) | Wall Speedup | Insn Reduction |
|----------|----|----------------------------------------|---------------------------------------|-------------:|---------------:|
| `telemetry_flat` | ser | `17,237 ns` / `65,323` / `45 B` | `595.7 ns` / `9,610` / `0 B` | `28.93x` | `6.80x` |
| `telemetry_flat` | dec | `31,496 ns` / `118,002` / `0 B` | `9,436 ns` / `76,093` / `0 B` | `3.34x` | `1.55x` |
| `packed_varints` | ser | `34,897 ns` / `234,472` / `0 B` | `15,380 ns` / `175,110` / `0 B` | `2.27x` | `1.34x` |
| `packed_varints` | dec | `57,780 ns` / `359,050` / `0 B` | `8,908 ns` / `98,020` / `0 B` | `6.49x` | `3.66x` |
| `deep_nested_tree` | ser | `76,261 ns` / `290,426` / `0 B` | `4,012 ns` / `34,244` / `0 B` | `19.01x` | `8.48x` |
| `deep_nested_tree` | dec | `122,964 ns` / `464,438` / `0 B` | `32,601 ns` / `225,786` / `0 B` | `3.77x` | `2.06x` |
| `wide_selective_route` | ser | `29,440 ns` / `117,008` / `0 B` | `4,931 ns` / `30,975` / `0 B` | `5.97x` | `3.78x` |
| `wide_selective_route` | dec | `10,595 ns` / `49,877` / `0 B` | `2,746 ns` / `21,999` / `0 B` | `3.86x` | `2.27x` |
| `map_and_strings` | ser | `31,017 ns` / `124,695` / `0 B` | `4,911 ns` / `42,824` / `0 B` | `6.32x` | `2.91x` |
| `map_and_strings` | dec | `52,080 ns` / `230,587` / `0 B` | `22,753 ns` / `122,261` / `0 B` | `2.29x` | `1.89x` |

## Pinned Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1 taskset -c 0`)

### Serialize (`ns/op`, `MiB/s`, `RetiredInstructions/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz Cold / Warm | Zed (Wave P6) |
|----------|-------------|--------------|-------------------|---------------|
| `telemetry_flat` | `355.9 ns` / `345.6 MiB/s` / `1,959 insns` / `108 B` | `576.1 ns` / `213.5 MiB/s` / `2,181 insns` / `44 B` | `80.3 / 83.5 ns` / `1,473.3 MiB/s` / `619 insns` / `0 B` | `595.7 ns` / `206.5 MiB/s` / `9,610 insns` / `0 B` |
| `packed_varints` | `15,473 ns` / `154.6 MiB/s` / `82,088 insns` / `24,544 B` | `10,041 ns` / `238.3 MiB/s` / `80,903 insns` / `0 B` | `1094.2 / 1093.9 ns` / `2,187.4 MiB/s` / `25,900 insns` / `0 B` | `15,380 ns` / `155.6 MiB/s` / `175,110 insns` / `0 B` |
| `deep_nested_tree` | `4,846 ns` / `77.5 MiB/s` / `28,185 insns` / `2,704 B` | `4,697 ns` / `80.0 MiB/s` / `19,150 insns` / `0 B` | `253.3 / 235.1 ns` / `1,598.0 MiB/s` / `3,785 insns` / `0 B` | `4,012 ns` / `93.7 MiB/s` / `34,244 insns` / `0 B` |
| `wide_selective_route` | `2,508 ns` / `159.7 MiB/s` / `11,091 insns` / `1,820 B` | `1,619 ns` / `247.5 MiB/s` / `10,044 insns` / `556 B` | `165.3 / 157.0 ns` / `2,550.9 MiB/s` / `2,043 insns` / `0 B` | `4,931 ns` / `81.2 MiB/s` / `30,975 insns` / `0 B` |
| `map_and_strings` | `8,952 ns` / `43.0 MiB/s` / `29,240 insns` / `1,946 B` | `6,772 ns` / `56.9 MiB/s` / `26,965 insns` / `522 B` | `104.2 / 114.2 ns` / `3,373.9 MiB/s` / `1,997 insns` / `0 B` | `4,911 ns` / `78.5 MiB/s` / `42,824 insns` / `0 B` |

### Deserialize (`ns/op`, `MiB/s`, `RetiredInstructions/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz (Lazy) | Zed (Wave P6) |
|----------|-------------|--------------|--------------|---------------|
| `telemetry_flat` | `1,174 ns` / `104.8 MiB/s` / `3,229 insns` / `95 B` | `997.1 ns` / `123.4 MiB/s` / `3,454 insns` / `31 B` | `295.6 ns` / `416.2 MiB/s` / `3,126 insns` / `0 B` | `9,436 ns` / `13.0 MiB/s` / `76,093 insns` / `0 B` |
| `packed_varints` | `8,413 ns` / `284.4 MiB/s` / `43,699 insns` / `24,544 B` | `5,006 ns` / `478.0 MiB/s` / `42,515 insns` / `0 B` | `5,646 ns` / `423.8 MiB/s` / `98,265 insns` / `0 B` | `8,908 ns` / `268.6 MiB/s` / `98,020 insns` / `0 B` |
| `deep_nested_tree` | `5,331 ns` / `70.5 MiB/s` / `32,387 insns` / `2,704 B` | `6,297 ns` / `59.7 MiB/s` / `23,360 insns` / `0 B` | `1,016 ns` / `369.9 MiB/s` / `16,196 insns` / `0 B` | `32,601 ns` / `11.5 MiB/s` / `225,786 insns` / `0 B` |
| `wide_selective_route` | `2,130 ns` / `188.1 MiB/s` / `9,337 insns` / `1,521 B` | `1,736 ns` / `230.7 MiB/s` / `8,300 insns` / `257 B` | `414.4 ns` / `966.5 MiB/s` / `6,472 insns` / `0 B` | `2,746 ns` / `145.9 MiB/s` / `21,999 insns` / `0 B` |
| `map_and_strings` | `8,016 ns` / `48.1 MiB/s` / `25,061 insns` / `1,637 B` | `2,484 ns` / `155.1 MiB/s` / `22,688 insns` / `213 B` | `1,492 ns` / `258.2 MiB/s` / `14,311 insns` / `0 B` | `22,753 ns` / `16.9 MiB/s` / `122,261 insns` / `0 B` |

![3-Way Protobuf Benchmark Chart](charts/protobuf_3way.svg)

## Architectural Analysis

- **Google C/C++ Protobuf**: `StockHeap` incurs heavy per-message heap traffic (`70`
  allocations / `2,704 B` on `deep_nested_tree`; `19` allocations / `24,544 B` on
  `packed_varints`). `StockArena` eliminates repeated-field and submessage heap allocs
  (`0 B` on `packed_varints` and `deep_nested_tree`).
- **Wolaz Protobuf**: Achieves `0.00 B/op` heap across all 5 workloads and leads
  serialization (`3.1x–13.5x` fewer retired instructions than Google). On
  `packed_varints` deserialization, Wolaz's two-pass `count_packed` scan executes
  `98,265` retired instructions — which **Zed Wave P6 (`98,020` instructions) now beats**.
- **Zed (Wave P6 Unboxed Pure-Leaf Overhaul)**: Eliminating the interprocedural
  `#stackOverflow` `UNTRACKED_BIT` taint cascade (`guarded = true` at call depth `>= 2`)
  by making all hot wire primitives pure leaf functions over bounded `i64`-unboxed
  domains, switching all 5 encoders (`enc_telemetry`, `enc_packed`, `enc_tree`,
  `enc_wide`, `enc_map`) to scalar-cursor reverse encoding with a single `rev_commit`,
  hoisting `TELEM_FRAME` into `BenchInputs`, and eliminating Perceus loop-result
  aliasing delivered **`1.34x–8.48x` instruction reductions**, **`2.27x–28.9x` wall-time
  speedups**, **`0.00 B/op` heap allocation across all 10/10 operations**, and a
  **`420.7 KB`** stripped ELF (`-49.4%`).

## Reproducing

```bash
ZEDC=/path/to/zedc benchmarks/protobuf_3way/build_and_run.sh
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 "$ZEDC" bench --require-pmu --dot-assign \
  benchmarks/protobuf_3way/zed/pmu_scaling.zed
```
