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
   encoder (Law M1 in-place `[int]` buffer, zero `memmove`, zero `encoder_context`) and
   single-pass register-resident decoder.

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
  AOT ELF (`524,560` bytes `< 1 MB`).
- **Stripped ELF Sizes**:
  - `bench_google`: `217,704` bytes (`212.6 KiB`, dynamically linked to `libprotobuf.so`)
  - `bench_wolaz`: `105,144` bytes (`102.7 KiB`, statically linked to `wolaz.o`)
  - `bench_zed`: `651,048` bytes (`635.8 KiB`, `< 1 MB`, `0` compiler symbols, `0` `.debug_*`)
  - `interop_zed`: `928,640` bytes (`906.9 KiB`, `< 1 MB`)
  - `zed_kernel_parity`: `524,560` bytes (`512.3 KiB`, `< 1 MB`)

## Pinned Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1 taskset -c 0`)

### Serialize (`ns/op`, `MiB/s`, `RetiredInstructions/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz Cold / Warm | Zed (Single-Pass) |
|----------|-------------|--------------|-------------------|-------------------|
| `telemetry_flat` | `225.2 ns` / `546.3 MiB/s` / `2,042 insns` / `108 B` | `241.2 ns` / `510.1 MiB/s` / `2,219 insns` / `44 B` | `62.3 / 62.2 ns` / `1,977 MiB/s` / `619 insns` / `0 B` | `11,518 ns` / `10.7 MiB/s` / `150,807 insns` / `45 B` |
| `packed_varints` | `7,699 ns` / `310.8 MiB/s` / `86,215 insns` / `24,544 B` | `4,029 ns` / `593.9 MiB/s` / `84,986 insns` / `0 B` | `1,048 / 1,037 ns` / `2,307 MiB/s` / `25,900 insns` / `0 B` | `318,909 ns` / `7.5 MiB/s` / `3,966,571 insns` / `0 B` |
| `deep_nested_tree` | `2,060 ns` / `182.4 MiB/s` / `29,393 insns` / `2,704 B` | `1,226 ns` / `306.4 MiB/s` / `19,410 insns` / `0 B` | `474 / 634 ns` / `792 MiB/s` / `3,717 insns` / `0 B` | `66,476 ns` / `5.7 MiB/s` / `839,827 insns` / `0 B` |
| `wide_selective_route` | `868.8 ns` / `461.1 MiB/s` / `11,431 insns` / `1,820 B` | `661.3 ns` / `605.7 MiB/s` / `10,340 insns` / `556 B` | `353.5 / 253.1 ns` / `1,583 MiB/s` / `2,042 insns` / `0 B` | `29,610 ns` / `13.5 MiB/s` / `361,644 insns` / `247 B` |
| `map_and_strings` | `2,858 ns` / `134.8 MiB/s` / `33,349 insns` / `1,946 B` | `5,204 ns` / `74.0 MiB/s` / `31,057 insns` / `522 B` | `99.6 / 298.0 ns` / `3,868 MiB/s` / `1,996 insns` / `0 B` | `28,373 ns` / `13.6 MiB/s` / `327,102 insns` / `162 B` |

### Deserialize (`ns/op`, `MiB/s`, `RetiredInstructions/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz (Lazy) | Zed (Single-Pass) |
|----------|-------------|--------------|--------------|-------------------|
| `telemetry_flat` | `570.0 ns` / `215.8 MiB/s` / `3,289 insns` / `95 B` | `543.9 ns` / `226.2 MiB/s` / `3,471 insns` / `31 B` | `234.2 ns` / `525.2 MiB/s` / `3,102 insns` / `0 B` | `22,938 ns` / `5.4 MiB/s` / `203,425 insns` / `10,336 B` |
| `packed_varints` | `4,855 ns` / `492.9 MiB/s` / `48,284 insns` / `24,544 B` | `2,341 ns` / `1,022 MiB/s` / `47,056 insns` / `0 B` | `8,885 ns` / `269.3 MiB/s` / `100,397 insns` / `0 B` | `447,663 ns` / `5.4 MiB/s` / `5,379,196 insns` / `2,432 B` |
| `deep_nested_tree` | `2,452 ns` / `153.2 MiB/s` / `33,694 insns` / `2,704 B` | `1,626 ns` / `231.1 MiB/s` / `23,719 insns` / `0 B` | `1,787 ns` / `210.3 MiB/s` / `16,767 insns` / `0 B` | `112,861 ns` / `3.3 MiB/s` / `1,173,481 insns` / `84,512 B` |
| `wide_selective_route` | `634.1 ns` / `631.7 MiB/s` / `10,423 insns` / `1,521 B` | `557.5 ns` / `718.4 MiB/s` / `9,343 insns` / `257 B` | `743.5 ns` / `538.7 MiB/s` / `6,490 insns` / `0 B` | `27,215 ns` / `14.7 MiB/s` / `305,041 insns` / `16,416 B` |
| `map_and_strings` | `5,444 ns` / `70.8 MiB/s` / `29,470 insns` / `1,637 B` | `3,738 ns` / `103.1 MiB/s` / `27,085 insns` / `213 B` | `10,269 ns` / `37.5 MiB/s` / `14,327 insns` / `0 B` | `42,518 ns` / `9.1 MiB/s` / `519,011 insns` / `13,984 B` |

![3-Way Protobuf Benchmark Chart](charts/protobuf_3way.svg)

## Architectural Analysis

- **Google C/C++ Protobuf**: `StockHeap` incurs heavy per-message heap traffic (`70`
  allocations / `2,704 B` on `deep_nested_tree`; `19` allocations / `24,544 B` on
  `packed_varints`). `StockArena` eliminates repeated-field and submessage heap allocs
  (`0 B` on `packed_varints` and `deep_nested_tree`) and cuts `packed_varints` decode
  latency by `2.07x` (`4,855 ns -> 2,341 ns`).
- **Wolaz Protobuf**: Achieves `0.00 B/op` heap across all 5 workloads and dominates
  serialization (`3.3x–16.7x` fewer retired instructions than Google). On
  `packed_varints` deserialization, however, Wolaz's two-pass `count_packed` scan
  executes `100,397` retired instructions (`2.13x` Google Arena's `47,056` instructions
  and `3.8x` slower in wall time).
- **Zed**: Eliminating wrapper structs (`RevBuf`, `DecVarint`, `*State`) in favor of
  uniquely-owned Law M1 in-place `[int]` buffers and register-resident loops reduced Zed
  serialization latency by `4.5x–7.8x` and brought `packed_varints` and `deep_nested_tree`
  serialization to `0.00 B/op` heap. Remaining instruction overhead vs. `-O3` C++ stems
  from boxed `[int]` element indexing (64-bit tagged words vs. raw `uint8_t*` byte
  pointers) and loop-carried boxing in `zedc`'s current Cranelift backend — directly
  highlighting the payoff of future packed `Bytes`/`[u8]` unboxed slice lowering.

## Reproducing

```bash
ZEDC=/path/to/zedc benchmarks/protobuf_3way/build_and_run.sh
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 "$ZEDC" bench --require-pmu --dot-assign \
  benchmarks/protobuf_3way/zed/pmu_scaling.zed
```
