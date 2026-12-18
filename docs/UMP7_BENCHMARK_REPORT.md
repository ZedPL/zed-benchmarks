# UMP-7 Core-0 Hardware-PMU Speed, Heap-Elision & Tiny-Binary Benchmark Report (§6.0)

## Environment & Methodology

- **Target Repository:** `ZedPL/zed-benchmarks` (`benchmarks/ump7_*` + untouched macro baselines `word_freq_hash`, `binary_trees`, `graph_dijkstra`).
- **Compiler & Runtime:** `zedc 0.1.0` (`ZedPL/zedc` with UMP static Perceus unique-owner fast paths + Map/Carrier/Codec/Cross-Fn fusion), compared against `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror`.
- **Measurement Protocol:**
  - All timings and user-space retired instructions pinned to Core 0 (`taskset -c 0`) via `perf_event_open(PERF_COUNT_HW_INSTRUCTIONS, exclude_kernel=1, inherit=1)` and `CLOCK_MONOTONIC` (median of 7 runs after 1 warmup).
  - Scaling & heap-elision gates executed via `taskset -c 0 env ZED_RT_ASSERT_UNIQUE=1 ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign` (`<= 9.0x` preferred, `< 10.5x` hard cap, `ExpectZero` on `bench_zero_*`, `live_objects() == 0`).
  - Stripped AOT ELFs audited via `zedc build --dot-assign --strip --no-dwarf --opt release` + `zedc check-exe` (`< 1 MB`, `0` `.debug_*` sections, `0` RPATH/RUNPATH entries, `0` compiler symbols).
  - **100% 3-Way Bit-Identical Stdout Parity:** Verified across `C11 -O3 == Zed --opt off == Zed --opt release` on all 8 workloads under `ZED_RT_ASSERT_UNIQUE=1`.

## 1. Apples-to-Apples Core-0 Wall Time, Retired Instructions & Stripped ELF Size

| Benchmark | Category | `N` | C11 `-O3` (ms) | C11 Insns | Zed `--opt off` (ms) | Zed `--opt rel` (ms) | Zed `--opt rel` Insns | Rel / Off (Insns) | Zed Rel / C11 (Wall) | Zed Rel / C11 (Insns) | Zed Stripped ELF |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `binary_trees` | Macro (Tree/RC) | 12 | 35.378 | 142,481,471 | 51.349 | **29.324** | **111,567,412** | 0.48x (2.08x) | **0.83x (Zed wins)** | **0.78x (Zed wins)** | 260,384 B (254 KiB) |
| `graph_dijkstra` | Macro (Graph/PQ) | 5,000 | 5.375 | 2,892,800 | 18.566 | 6.159 | 3,689,122 | 0.06x (15.99x) | 1.15x | 1.28x | 276,768 B (270 KiB) |
| `word_freq_hash` | Macro (Hash/Text) | 50,000 | 15.731 | 23,368,412 | 72.102 | 19.072 | 43,622,698 | 0.13x (7.90x) | 1.21x | 1.87x | 272,672 B (266 KiB) |
| `ump7_sm_product` | Law M4 (FSM) | 16,384 | 2.745 | 1,372,974 | 15.845 | 7.884 | 12,397,132 | 0.26x (3.92x) | 2.87x | 9.03x | 268,576 B (262 KiB) |
| `ump7_perceus_unique` | Static Perceus | 32,768 | 3.860 | 4,065,753 | 13.642 | 12.352 | 38,238,042 | 0.81x (1.24x) | 3.20x | 9.40x | 334,112 B (326 KiB) |
| `ump7_map_fusion` | Law M1/M2a/M2b | 16,384 | 8.298 | 3,576,466 | 37.828 | 42.016 | 65,442,192 | 0.88x (1.13x) | 5.06x | 18.30x | 346,400 B (338 KiB) |
| `ump7_json_parse` | Macro (JSON) | 8,192 | 15.359 | 34,318,637 | 178.601 | 102.705 | 368,068,018 | 0.57x (1.74x) | 6.69x | 10.72x | 293,152 B (286 KiB) |
| `ump7_codec_pipeline` | Codec + `0 B` | 8,192 | 4.798 | 643,603 | 67.355 | 61.412 | 181,177,372 | 0.89x (1.12x) | 12.80x | 281.50x | 350,496 B (342 KiB) |

*Stripped C11 `-O3` ELF sizes range from 14,512 B to 18,608 B (dynamically linked against `libc`/`libm`). All 8 stripped Zed AOT ELFs are 260 KiB – 350 KiB (`< 1 MB`), self-contained with the Perceus runtime, `0` `.debug_*` sections, `0` RPATH/RUNPATH entries, and `0` compiler symbols.*

## 2. Core-0 Hardware-PMU `1x -> 8x` Scaling & `ExpectZero` Heap-Elision Audit

| Suite | Benchmark Function | Sizes (`1x -> 8x`) | Retired Instructions (`1x -> 8x`) | Work Ratio | Heap Bytes (`1x -> 8x`) | Bytes Ratio | Policy / Verdict |
| --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| `ump7_codec_pipeline` | `bench_zero_ump7_codec_fused` | `512 -> 4096` | `83,250 -> 642,354` | 7.72x | **`0 -> 0 B`** | **0 B (`ExpectZero`)** | **PASS** |
| `ump7_sm_product` | `bench_zero_ump7_sm_fused` | `2048 -> 16384` | `658,628 -> 5,243,494` | 7.96x | **`0 -> 0 B`** | **0 B (`ExpectZero`)** | **PASS** |
| `ump7_perceus_unique` | `bench_ump7_perceus_map` | `2048 -> 16384` | `1,367,428 -> 9,022,852` | 6.60x | **`10,064 -> 10,064 B`** | **1.00x (`O(1)` heap)** | **PASS** |
| `ump7_map_fusion` | `bench_ump7_map_m2a` | `1024 -> 8192` | `1,020,162 -> 4,588,034` | 4.50x | **`11,208 -> 11,208 B`** | **1.00x (`O(1)` heap)** | **PASS** |
| `ump7_perceus_unique` | `bench_ump7_perceus_array` | `2048 -> 16384` | `6,166,244 -> 48,996,529` | 7.95x | `90,392 -> 721,248 B` | 7.98x | **PASS** |
| `ump7_map_fusion` | `bench_ump7_map_m1` | `1024 -> 8192` | `9,430,992 -> 81,585,825` | 8.65x | `181,520 -> 1,452,824 B` | 8.00x | **PASS (Unfused)** |
| `ump7_map_fusion` | `bench_ump7_map_m2b` | `1024 -> 8192` | `4,587,865 -> 36,496,949` | 7.96x | `163,760 -> 1,310,712 B` | 8.00x | **PASS (Unfused)** |
| `ump7_sm_product` | `bench_ump7_sm_m4` | `2048 -> 16384` | `1,855,604 -> 14,498,092` | 7.81x | `65,896 -> 524,720 B` | 7.96x | **PASS (Unfused)** |
| `ump7_codec_pipeline` | `bench_ump7_codec_wire` | `512 -> 4096` | `44,900,132 -> 365,502,124` | 8.14x | `471,672 -> 3,791,144 B` | 8.04x | **PASS (Unfused)** |
| `ump7_json_parse` | `bench_ump7_json_parse` | `512 -> 4096` | `63,851,566 -> 532,516,233` | 8.34x | `483,709 -> 3,876,713 B` | 8.01x | **PASS** |
| Negative Control | `bench_neg_quadratic` (`O(n^2)`) | `64 -> 512` | `62.45x > 10.5x` | 62.45x | — | — | **FAIL-CLOSED OK** |

*Every positive benchmark passes the preferred `<= 9.0x` hardware-PMU work ratio (`4.50x`–`8.65x`), with zero RC leaks (`live_objects() == 0` under `ZED_RT_ASSERT_UNIQUE=1`). Both `bench_zero_ump7_codec_fused` and `bench_zero_ump7_sm_fused` pass strict `ExpectZero` (`0 -> 0 B` heap).*

## 3. Pinpointed Compiler Hotspots Where C11 `-O3` Still Beats Zed (Dispatch List)

Every benchmark where C11 `-O3` outperforms Zed `--opt release` maps to a concrete, actionable compiler optimization gap:

### P0 — Multi-Stage `Bytes` Codec & Record Stream Fusion (`ump7_codec_pipeline`: 12.80x wall / 281.5x insns)
- **Observation:** While 4-stage `[int]` pipeline `bench_zero_ump7_codec_fused` deforests cleanly to **`0 B` heap** and only **157 insns/packet**, the 3-stage `Bytes -> Bytes -> [Frame] -> int` wire codec (`bench_ump7_codec_wire`) allocates **3,791,144 B** (`925 B/frame`) and retires **89,234 insns/frame** at `N=4096`.
- **Root Causes:**
  1. `decode_hex` allocates `N` tiny 4-byte `Bytes(b0, b1, b2, b3)` heap buffers and merges them via `concat_bytes_balanced`, instead of `crates/zed-opt/src/codec_fuse/` and `crates/zed-opt/src/carrier_fuse/` fusing `decode_hex -> parse_tlv_frames -> sum_matching_frames` into a single `0 B` streaming byte cursor.
  2. `sum_matching_frames` binds `matched = frames.where(...)` and consumes both `matched.len` and `matched.fold(...)`, preventing vertical fusion of `.where` + `.fold` and materializing a second `[Frame]` vector.
- **Compiler Fix Target:** Extend `crates/zed-opt/src/codec_fuse/` to recognize `Bytes(b0..b3)` chunk-push + balanced concat producers and fuse `Bytes -> [Struct] -> (.where, .len, .fold)` multi-use consumers into a single-pass scalar accumulator (`0 B` intermediate heap). Expected gain: **> 30x instruction reduction**.

### P0 — Law M1 & Law M2b Cross-Function Map Deforestation (`ump7_map_fusion`: 5.06x wall / 18.30x insns)
- **Observation:** `bench_ump7_map_m1` (`build_injective_map -> fold_injective_map`) allocates **1,452,824 B** at `N=8192` (`81.59M` insns), and `bench_ump7_map_m2b` (`build_injective_map -> query_point`) allocates **1,310,712 B** (`36.50M` insns). In both cases, `--opt release` barely improves over `--opt off` (`1.13x` insns) and is slightly slower on wall time due to code layout.
- **Root Causes:**
  1. `crates/zed-opt/src/fold_plan_zir_map.rs` / `online_reduce_fuse` did not trigger Law M1 (injective key `3 * i + 7` -> commutative `(sum, xor)` fold over `m.keys` + `m.get(k)`) across the `build_injective_map` / `fold_injective_map` call boundary.
  2. Law M2b point query (`query_point(build_injective_map(n), target_k)`) materialized the full `Map(int, int)` instead of rewriting to a direct single-iteration key-match check (`0 B` heap, `O(1)` on affine injective keys).
- **Compiler Fix Target:** Inline or interprocedurally match `MapBuild` producers paired with `MapKeys + MapGet` commutative folds (Law M1) and single `MapGet` consumers (Law M2b) in `crates/zed-opt/src/fold_plan_zir_map.rs` and `crates/zed-opt/src/cross_fn_fuse/`. Expected gain: **15x–50x speedup** and **`0 B` heap (`ExpectZero`)**.

### P1 — `Bytes` Byte-Indexing BCE & String-Builder Lowering (`ump7_json_parse`: 6.69x wall / 10.72x insns)
- **Observation:** `ump7_json_parse` scales cleanly (`8.34x` insns, `8.01x` heap) but retires **10.72x** more instructions than C11 `-O3` (`368.1M` vs `34.3M`).
- **Root Causes:**
  1. Inner parser loops (`parse_json_bytes`, `scan_json_string`, `scan_json_int`) execute `raw[p] else #outOfBounds -> 0` via runtime `Bytes` indexing calls rather than hoisting `(data_ptr, len)` out of the `Theta` loop and emitting an unchecked `load.u8` when `0 <= p < len` is proven by the loop guard.
  2. `format_json_entry` allocates small `Utf8String` slices per integer via recursive `fmt_uint` + 15-element `[Utf8String]` + `.concat("")` per object (`3.88 MB` at `N=4096`).
- **Compiler Fix Target:** Hoist `Bytes` raw pointer/length in `crates/zed-opt/src/theta_licm.rs` + `crates/zed-codegen/` for proven-in-bounds `BytesGet` inside `while p < len` loops, and add an inline `int -> Utf8String` stack formatter / fused string-builder sink. Expected gain: **4x–6x speedup**.

### P1 — Polyvariant `Unique` Specialization & Inline `PVec` Fast Path (`ump7_perceus_unique`: 3.20x wall / 9.40x insns)
- **Observation:** `bench_ump7_perceus_map` already achieves **`1.00x` O(1) heap** (`10,064 -> 10,064 B`) via `zed-rt`'s unique-owner `FlatMap`/`PMap` fast path, and `bench_ump7_perceus_array` scales at `7.95x` insns. However, `--opt release` only reduces instructions by `1.24x` over `--opt off` (`47.44M -> 38.24M`), leaving a `9.40x` instruction gap vs C11 `-O3`.
- **Root Cause:** `mutate_unique_step` is called from both a `Unique` loop (`run_unique_array`) and a `Shared` caller (`run_shared_cow`). Without polyvariant `Unique`-specialized cloning (`crates/zed-opt/src/rc_specialize/`) + inline flat-`PVec` pointer/len/cap fast paths in `crates/zed-codegen/`, every `set`/`push`/`pop` pays a full `zed-rt` FFI call and dynamic RC check.
- **Compiler Fix Target:** Specialize `mutate_unique_step$unique` in `crates/zed-opt/src/rc_specialize/` and inline the `rc == 1 && len < cap` flat-`PVec` fast path in `crates/zed-codegen/`. Expected gain: **4x–6x speedup**.

### P2 — Law M4 Nested-Loop State-Machine Product Co-Specialization (`ump7_sm_product`: 2.87x wall / 9.03x insns)
- **Observation:** The manually lockstepped `bench_zero_ump7_sm_fused` achieves **`0 B` heap** (`5.24M` insns at `N=16384`), whereas modular `decode_rle_stream -> scan_marker_fsm` (`bench_ump7_sm_m4`) still allocates **`524,720 B`** and retires **`14.50M` insns** (`2.77x` more) because the nested `loop r` inside `decode_rle_stream` prevents `sm_fuse` from forming the product state machine.
- **Compiler Fix Target:** Extend `crates/zed-opt/src/sm_fuse/` to lift inner constant-bounded / RLE emission loops (`loop r { while r < run_len; acc' = acc.push(tok) }`) into a streaming producer transition so Law M4 fuses `decode_rle_stream -> scan_marker_fsm` directly into `fused_fsm_stream` (`0 B` heap, early exit before decoding the remaining 40% of pairs). Expected gain: **2.8x instruction reduction** and **`0 B` heap (`ExpectZero`)**.

### P3 — Macro Kernels Already Near or Ahead of C11 `-O3` (`binary_trees`, `graph_dijkstra`, `word_freq_hash`)
- **`binary_trees` (0.83x wall / 0.78x insns):** Zed already beats GCC `-O3 -march=native -flto` C11.
- **`graph_dijkstra` (1.15x wall / 1.28x insns):** Within 15% of C11 `-O3`; remaining 28% instruction delta is `PVec` bounds/header overhead on `dist`/`heads`/`pool` updates.
- **`word_freq_hash` (1.21x wall / 1.87x insns):** Within 21% of C11 `-O3`; remaining delta is `PVec` probe indexing in `probe_slot`.
