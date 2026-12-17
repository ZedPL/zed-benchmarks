# 3-Way Protobuf Serialization & Deserialization Benchmark Suite

Rigorous, reproducible 3-way Protobuf benchmark suite comparing:

1. **Google C/C++ Protobuf (`protoc 3.21.12` / `libprotobuf`, `g++ -O3 -march=native`)** —
   both `StockHeap` (`ParseFromArray` / `SerializeToArray`) and `StockArena`
   (`google::protobuf::Arena`).
2. **Wolaz Protobuf (`v1.0.2`, `a025df3`, `g++ -O3 -march=native`)** — built from
   upstream `https://github.com/woven-by-toyota/wolaz-protobuf` (`protoc-gen-wolaz` +
   `runtime/src/wolaz.cpp`), measuring both `cold` (fresh `encoder_context`) and `warm`
   (reused `encoder_context`) serialize paths, plus lazy decode (`0.00 B/op` heap).
3. **Zed (`zedc build --opt release --strip`)** — pure-Zed single-pass reverse-buffer
   encoder (Law M1 in-place `[int]` buffer, scalar-cursor packed varints, single-commit
   field writers, zero `memmove`, zero `encoder_context`) and single-pass decoder with
   inline 1-byte tag/varint fast paths and branchless Mersenne `2^31 - 1` checksum
   reduction.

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
- **4-Way Zed Parity PASS**: `zed/kernel_parity.zed` produces identical combined
  checksum `1462395538` across `--interp`, `--opt off`, `--opt release`, and stripped
  AOT ELF (`540,288` bytes `< 1 MB`).
- **Core-0 PMU `1x -> 8x` Scaling PASS**: `packed_encode_linear` (`5.97x`),
  `packed_decode_linear` (`8.30x`), `selective_skip_const` (`1.00x`), with both
  fail-closed negative controls (`neg_quadratic_pmu`, `neg_alloc_pmu`) rejecting as
  expected.
- **Stripped ELF Sizes**:
  - `bench_google`: `217,704` bytes (`212.6 KiB`, dynamically linked to `libprotobuf.so`)
  - `bench_wolaz`: `105,144` bytes (`102.7 KiB`, statically linked to `wolaz.o`)
  - `bench_zed`: `675,344` bytes (`659.5 KiB`, `< 1 MB`, `0` compiler symbols)
  - `interop_zed`: `980,464` bytes (`957.5 KiB`, `< 1 MB`, `0` compiler symbols)
  - `zed_kernel_parity`: `540,288` bytes (`527.6 KiB`, `< 1 MB`, `0` compiler symbols)

## Wave P5 Single-Pass Overhaul — Before vs. After (Zed Core-0 PMU, 20k Base Iters)

| Workload | Op | Before P5 (`ns/op` / `insns` / `heap`) | After P5 (`ns/op` / `insns` / `heap`) | Wall Speedup | Insn Reduction |
|----------|----|----------------------------------------|---------------------------------------|-------------:|---------------:|
| `telemetry_flat` | ser | `11,517.9 ns` / `150,807` / `45 B` | `3,539.1 ns` / `59,988` / `45 B` | `3.25x` | `2.51x` |
| `telemetry_flat` | dec | `22,938.1 ns` / `203,425` / `10,336 B` | `7,180.4 ns` / `121,742` / `0 B` | `3.19x` | `1.67x` |
| `packed_varints` | ser | `318,908.6 ns` / `3,966,571` / `0 B` | `8,587.4 ns` / `222,167` / `0 B` | `37.14x` | `17.85x` |
| `packed_varints` | dec | `447,663.5 ns` / `5,379,196` / `2,432 B` | `13,198.7 ns` / `338,815` / `0 B` | `33.92x` | `15.88x` |
| `deep_nested_tree` | ser | `66,476.2 ns` / `839,827` / `0 B` | `7,758.3 ns` / `136,716` / `0 B` | `8.57x` | `6.14x` |
| `deep_nested_tree` | dec | `112,860.6 ns` / `1,173,481` / `84,512 B` | `28,244.3 ns` / `461,780` / `0 B` | `4.00x` | `2.54x` |
| `wide_selective_route` | ser | `29,609.5 ns` / `361,644` / `247 B` | `4,832.7 ns` / `84,392` / `0 B` | `6.13x` | `4.29x` |
| `wide_selective_route` | dec | `27,215.4 ns` / `305,041` / `16,416 B` | `2,546.0 ns` / `47,877` / `0 B` | `10.69x` | `6.37x` |
| `map_and_strings` | ser | `28,372.9 ns` / `327,102` / `162 B` | `3,252.8 ns` / `63,860` / `0 B` | `8.72x` | `5.12x` |
| `map_and_strings` | dec | `42,517.9 ns` / `519,011` / `13,984 B` | `11,183.4 ns` / `218,751` / `0 B` | `3.80x` | `2.37x` |

## Pinned Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1 taskset -c 0`)

### Serialize (`ns/op`, `MiB/s`, `RetiredInstructions/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz Cold / Warm | Zed (Wave P5) |
|----------|-------------|--------------|-------------------|---------------|
| `telemetry_flat` | `120.9 ns` / `1,017 MiB/s` / `1,953 insns` / `108 B` | `126.7 ns` / `971 MiB/s` / `2,173 insns` / `44 B` | `68.5 / 66.7 ns` / `1,843 MiB/s` / `619 insns` / `0 B` | `3,539 ns` / `34.8 MiB/s` / `59,988 insns` / `45 B` |
| `packed_varints` | `3,493 ns` / `685 MiB/s` / `82,088 insns` / `24,544 B` | `3,438 ns` / `696 MiB/s` / `80,901 insns` / `0 B` | `1,022 / 1,017 ns` / `2,352 MiB/s` / `25,900 insns` / `0 B` | `8,587 ns` / `278.6 MiB/s` / `222,167 insns` / `0 B` |
| `deep_nested_tree` | `1,968 ns` / `191 MiB/s` / `28,170 insns` / `2,704 B` | `1,167 ns` / `322 MiB/s` / `19,133 insns` / `0 B` | `245 / 240 ns` / `1,567 MiB/s` / `3,717 insns` / `0 B` | `7,758 ns` / `48.4 MiB/s` / `136,716 insns` / `0 B` |
| `wide_selective_route` | `774.9 ns` / `517 MiB/s` / `11,060 insns` / `1,820 B` | `634.7 ns` / `631 MiB/s` / `10,010 insns` / `556 B` | `152.3 / 154.7 ns` / `2,630 MiB/s` / `2,043 insns` / `0 B` | `4,833 ns` / `82.9 MiB/s` / `84,392 insns` / `0 B` |
| `map_and_strings` | `2,604 ns` / `148 MiB/s` / `29,194 insns` / `1,946 B` | `2,231 ns` / `173 MiB/s` / `26,918 insns` / `522 B` | `109.2 / 107.2 ns` / `3,594 MiB/s` / `1,996 insns` / `0 B` | `3,253 ns` / `118.5 MiB/s` / `63,860 insns` / `0 B` |

### Deserialize (`ns/op`, `MiB/s`, `RetiredInstructions/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz (Lazy) | Zed (Wave P5) |
|----------|-------------|--------------|--------------|---------------|
| `telemetry_flat` | `262.8 ns` / `468 MiB/s` / `3,229 insns` / `95 B` | `277.6 ns` / `443 MiB/s` / `3,451 insns` / `31 B` | `225.9 ns` / `545 MiB/s` / `3,102 insns` / `0 B` | `7,180 ns` / `17.1 MiB/s` / `121,742 insns` / `0 B` |
| `packed_varints` | `2,163 ns` / `1,106 MiB/s` / `43,160 insns` / `24,544 B` | `2,065 ns` / `1,159 MiB/s` / `41,974 insns` / `0 B` | `5,439 ns` / `440 MiB/s` / `100,334 insns` / `0 B` | `13,199 ns` / `181.3 MiB/s` / `338,815 insns` / `0 B` |
| `deep_nested_tree` | `2,244 ns` / `167 MiB/s` / `32,409 insns` / `2,704 B` | `1,550 ns` / `242 MiB/s` / `23,380 insns` / `0 B` | `990.5 ns` / `379 MiB/s` / `16,767 insns` / `0 B` | `28,244 ns` / `13.3 MiB/s` / `461,780 insns` / `0 B` |
| `wide_selective_route` | `584.4 ns` / `685 MiB/s` / `9,323 insns` / `1,521 B` | `515.1 ns` / `778 MiB/s` / `8,287 insns` / `257 B` | `361.4 ns` / `1,108 MiB/s` / `6,512 insns` / `0 B` | `2,546 ns` / `157.3 MiB/s` / `47,877 insns` / `0 B` |
| `map_and_strings` | `2,511 ns` / `153 MiB/s` / `25,157 insns` / `1,637 B` | `2,220 ns` / `174 MiB/s` / `22,785 insns` / `213 B` | `1,402 ns` / `275 MiB/s` / `14,327 insns` / `0 B` | `11,183 ns` / `34.5 MiB/s` / `218,751 insns` / `0 B` |

![3-Way Protobuf Benchmark Chart](charts/protobuf_3way.svg)

## Architectural Analysis

- **Google C/C++ Protobuf**: `StockHeap` incurs heavy per-message heap traffic (`70`
  allocations / `2,704 B` on `deep_nested_tree`; `19` allocations / `24,544 B` on
  `packed_varints`). `StockArena` eliminates repeated-field and submessage heap allocs
  (`0 B` on `packed_varints` and `deep_nested_tree`).
- **Wolaz Protobuf**: Achieves `0.00 B/op` heap across all 5 workloads and dominates
  serialization (`3.1x–13.5x` fewer retired instructions than Google). On
  `packed_varints` deserialization, Wolaz's two-pass `count_packed` scan executes
  `100,334` retired instructions (`2.39x` Google Arena's `41,974` instructions).
- **Zed (Wave P5 Single-Pass Overhaul)**: Fusing `count_packed_span` + `sum_packed_span`
  into a single-pass inline 1/2/3/4-byte varint decoder (`fold_packed_span`), carrying a
  scalar write cursor across all 512 varints in `rev_put_packed_varints`, collapsing
  `deep_nested_tree` interior nodes from 2-pass to 1-pass inline child-span capture,
  replacing 64-bit `idiv` checksum reductions with exact branchless Mersenne `2^31 - 1`
  shift-and-add (`mod_m31`), and hoisting long strings into `BenchInputs` achieved
  **`3.19x–37.14x` wall-time speedups**, **`1.67x–17.85x` instruction reductions**, and
  **`0.00 B/op` heap allocation across 9/10 operations** (including all 5 decoders).

## Reproducing

```bash
ZEDC=/path/to/zedc benchmarks/protobuf_3way/build_and_run.sh
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 "$ZEDC" bench --require-pmu --dot-assign \
  benchmarks/protobuf_3way/zed/pmu_scaling.zed
```
