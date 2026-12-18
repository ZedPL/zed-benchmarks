# 4-Way Protobuf Serialization & Deserialization Benchmark Suite

Rigorous, reproducible 4-way Protobuf benchmark suite comparing:

1. **Google C/C++ Protobuf (`protoc 3.21.12` / `libprotobuf`, `g++ -O3 -march=native`)** —
   both `StockHeap` (`ParseFromArray` / `SerializeToArray`) and `StockArena`
   (`google::protobuf::Arena`).
2. **Wolaz Protobuf (`v1.0.2`, `a025df3`, `g++ -O3 -march=native`)** — built from
   upstream `https://github.com/woven-by-toyota/wolaz-protobuf` (`protoc-gen-wolaz` +
   `runtime/src/wolaz.cpp`), measuring both `cold` (fresh `encoder_context`) and `warm`
   (reused `encoder_context`) serialize paths, plus lazy decode (`0.00 B/op` heap).
3. **Rust `buffa` (`v0.9.2`, `54a5a07`, `target-cpu=native`, `std` + `fast-utf8`)** —
   built from upstream `buffa` (`opt-level = 3`, `lto = "fat"`, `codegen-units = 1`,
   `panic = "abort"`, `strip = "symbols"`, `json`/`text`/`reflect` disabled),
   measuring `buffa_owned` (`Message::encode` / `decode_from_slice`), `buffa_view`
   (`ViewEncode::encode_with_cache` / `decode_view`), and `buffa_lazy`
   (`LazyMessageView::decode_lazy`).
4. **Zed (`zedc` Round 4, `zedc build --opt release --strip --dot-assign`)** — pure-Zed
   single-pass scalar-cursor reverse-buffer encoder (`wire_enc.zed`, `tree_enc.zed`)
   and zero-alloc decoder (`wire.zed`, `workloads.zed`, `workloads_wide.zed`,
   `workloads_map.zed`, `tree_workload.zed`) using pure-leaf bounded `i64`-unboxed
   domain types (`Byte`, `Pos`, `M31`, `U32`, `U62`, `I60`, `I62`, `ByteBuf`),
   Perceus `RC=1` in-place mutation (`0.00 B/op` heap across all 10/10 operations),
   hotness leaf inlining, and symbolic loop bounds-check elimination.

## Shared Proto3 Workloads (`schema/bench.proto`)

| # | Workload | Bytes | Checksum | Focus |
|---|----------|------:|---------:|-------|
| 1 | `telemetry_flat` | 129 | `1858438902` | Flat frame: varint, `sint64`, fixed, double, UTF-8 |
| 2 | `packed_varints` | 2509 | `2029532451` | 512 packed `int64` + 512 packed `uint32` varints |
| 3 | `deep_nested_tree` | 394 | `2118477131` | 5-level binary tree (31 submessages + `oneof`s) |
| 4 | `wide_selective_route` | 420 | `1724868095` | 26 fields; selective decode of 3 routing fields |
| 5 | `map_and_strings` | 404 | `553560104` | 12 `map<string, int64>` + UTF-8 + tags + `bytes` |

## Cross-Implementation Wire Interop & 4-Way Parity

- **60/60 Cross-Implementation Wire Interop PASS**: Every encoder (`google`, `wolaz`,
  `buffa`, `zed`) verified by all 3 other decoders across all 5 workloads (`12`
  directions x `5` workloads = `60/60` PASS).
- **4-Way Zed Parity PASS (`ZED_RT_ASSERT_UNIQUE=1`)**: `zed/kernel_parity.zed`
  produces identical combined checksum `1462395538` across `--interp`, `--opt off`,
  `--opt release`, and stripped AOT ELF (`420,128` bytes `< 1 MB`).
- **Core-0 PMU `1x -> 8x` Scaling PASS**:
  - Zed: `packed_encode_linear` (`4.63x`), `packed_decode_linear` (`7.86x`),
    `selective_skip_const` (`1.00x`), with both fail-closed negative controls
    (`neg_quadratic_pmu`, `neg_alloc_pmu`) rejecting as expected.
  - Rust `buffa`: `PackedVarintsView::decode_view` `N = 128 -> 1024` verified linear in
    `[4.0x, 12.0x]` under Core-0 PMU, plus quadratic blowup negative control (`> 20x`).
- **Stripped ELF Sizes (all `< 1 MB`, `0` debug/symtab/RPATH/compiler symbols)**:
  - `bench_wolaz`: `109,216` bytes (statically linked to `wolaz.o`)
  - `bench_google`: `193,000` bytes (dynamically linked to `libprotobuf.so`)
  - `neg_alloc_pmu`: `293,272` bytes
  - `neg_quadratic_pmu`: `297,368` bytes
  - `plot_protobuf_3way`: `346,400` bytes (pure-Zed SVG chart generator)
  - `pmu_scaling`: `383,384` bytes
  - `zed_kernel_parity`: `420,128` bytes
  - `bench_zed`: `567,704` bytes
  - `bench_buffa`: `610,448` bytes (static Rust LTO+strip, `json`/`text`/`reflect` off)

## Pinned Core-0 Hardware-PMU Results (`taskset -c 0`, 20k Base Iters)

All Zed cells allocate **`0 B/op`** heap.

### Serialize (`RetiredInstructions/op`)

| Workload | G-Heap | G-Arena | Wolaz | Buffa-O | Buffa-V | Zed (R4 Opt) |
|----------|-------:|--------:|------:|--------:|--------:|-------------:|
| `telemetry_flat` | 1,953 | 2,173 | 619 | 1,216 | 879 | **7,832** |
| `packed_varints` | 82,088 | 80,901 | 25,900 | 50,394 | 33,577 | **132,773** |
| `deep_nested_tree` | 28,170 | 19,133 | 3,717 | 12,550 | 5,638 | **35,383** |
| `wide_selective_route` | 11,060 | 10,010 | 2,043 | 4,149 | 2,464 | **26,262** |
| `map_and_strings` | 29,195 | 26,922 | 1,996 | 15,677 | 1,974 | **41,045** |

### Deserialize (`RetiredInstructions/op`)

| Workload | G-Heap | G-Arena | Wolaz | Buffa-O | Buffa-V | Buffa-L | Zed (R4 Opt) |
|----------|-------:|--------:|------:|--------:|--------:|--------:|-------------:|
| `telemetry_flat` | 3,229 | 3,451 | 3,102 | 2,626 | 2,134 | 2,101 | **11,781** |
| `packed_varints` | 43,160 | 41,974 | 63,554 | 32,448 | 35,403 | 35,415 | **63,237** |
| `deep_nested_tree` | 32,409 | 23,380 | 16,907 | 18,771 | 17,334 | 16,112 | **21,563** |
| `wide_selective_route` | 9,323 | 8,287 | 5,612 | 5,675 | 3,778 | 3,675 | **5,281** |
| `map_and_strings` | 25,158 | 22,783 | 14,384 | 16,418 | 10,574 | 10,444 | **20,941** |

![4-Way Protobuf Benchmark Chart](charts/protobuf_3way.svg)

## Architectural Analysis

- **Google C/C++ Protobuf**: `StockHeap` incurs heavy per-message heap traffic (`70`
  allocations / `2,704 B` on `deep_nested_tree`; `19` allocations / `24,544 B` on
  `packed_varints`). `StockArena` eliminates repeated-field and submessage heap allocs
  (`0 B` on `packed_varints` and `deep_nested_tree`).
- **Wolaz Protobuf**: Achieves `0.00 B/op` heap across all 5 workloads and leads
  serialization on 4 of 5 workloads (`telemetry_flat`, `packed_varints`,
  `deep_nested_tree`, `wide_selective_route`).
- **Rust `buffa` (`v0.9.2`)**: Leads all 5 deserialize workloads in retired
  instructions (`telemetry_flat` `2,101` at `0.00 B/op`, `packed_varints` `32,448`,
  `deep_nested_tree` `16,112` at `960 B/op`, `wide_selective_route` `3,675`,
  `map_and_strings` `10,444`) and edges out Wolaz on `map_and_strings` serialize
  (`1,974` vs `1,996` at `0.00 B/op`).
- **Zed (Round 4)**: Pure-leaf bounded `i64`-unboxed domains, scalar-cursor reverse
  encoding, Perceus `RC=1` in-place mutation (`0.00 B/op` heap across all 10/10 ops),
  state-packed decoders, and bounded loop induction cut `telemetry_flat` decode by
  `61.3%` (`30,418 -> 11,781`), beat **Google Heap, Google Arena, Wolaz, AND Buffa
  Owned** on `wide_selective_route` decode (`5,281` insns / `0 B`), beat **Google Heap
  AND Google Arena** on `deep_nested_tree` (`21,563`) and `map_and_strings`
  (`20,941`), and beat **Wolaz** on `packed_varints` decode (`63,237` vs `63,554`).

## Reproducing

```bash
# Build & test Zed (Core-0 PMU + 4-way parity):
make -C benchmarks/protobuf_3way ZEDC=/path/to/zedc test

# Regenerate pure-Zed SVG chart:
make -C benchmarks/protobuf_3way ZEDC=/path/to/zedc chart

# Full 4-way benchmark + 60/60 wire interop:
ZEDC=/path/to/zedc benchmarks/protobuf_3way/build_and_run.sh
```
