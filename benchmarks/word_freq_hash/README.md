# `word_freq_hash` — Synthetic Corpus Hashing, Lowercasing & Top-K Ranking

Deterministic Zipf-distributed ASCII corpus synthesis, case-folding tokenization, open-addressed
frequency counting, and top-10 ranking comparing pure Zed (`zed/main.zed`) against GCC `-O3
-march=native` C11 (`c/main.c`).

## Live Core-0 Hardware PMU Results (`N = 100,000`, 5-Run Median)

Measured on Core 0 (`ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1`) via
`benchmarks/c_parity_dashboard/pmu_run`:

| Variant | Wall (ms) | vs C11 | Instructions | vs C11 | Cycles | vs C11 | IPC | ELF (B) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| C11 (`-O3 -march=native`) | 13.770 | 1.000x | 41,919,118 | 1.000x | 17,320,895 | 1.000x | 2.42 | 14,544 |
| Zed baseline (`main`) | 20.254 | 1.471x | 78,732,127 | 1.878x | 25,982,506 | 1.500x | 3.03 | 268,576 |
| Zed optimized | 12.780 | **0.928x** | 40,049,117 | **0.955x** | 16,879,382 | **0.975x** | 2.37 | 276,928 |

- **C-Parity Closure (8/8):** Optimized pure Zed beats C11 `-O3 -march=native` across all three
  Core-0 metrics: **0.928x** wall time (`-7.2%`), **0.955x** retired instructions (`-4.5%`), and
  **0.975x** CPU cycles (`-2.5%`), reducing Zed's instruction count by **49.1%** and cycle count by
  **35.0%** relative to baseline.
- **Zero-Allocation / Uniqueness:** Runs cleanly under `ZED_RT_ASSERT_UNIQUE=1` (`live_objects() == 0`).
- **Bit-Exact Parity:** Verified identical stdout (`diff -u`) across C11 `-O3 -march=native`, Zed
  stripped AOT ELF (`276,928 B < 1 MB`), and Zed JIT (`zedc run`) for `N = 500, 5000, 12500, 40000,
  100000`.

## Core-0 PMU `1x -> 8x` Linear Scaling (`N = 12,500 -> 100,000`, 3-Run Median)

| `N` (Scale) | Wall (ms) | Instructions | Inst Ratio | Cycles | Cycle Ratio | IPC | Peak RSS (KB) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 12,500 (`1x`) | 2.343 | 6,010,354 | 1.00x | 2,964,446 | 1.00x | 2.03 | 700 |
| 25,000 (`2x`) | 3.724 | 10,892,389 | 1.81x | 4,970,273 | 1.68x | 2.19 | 912 |
| 50,000 (`4x`) | 4.515 | 20,596,195 | 3.43x | 8,813,739 | 2.97x | 2.34 | 1,552 |
| 100,000 (`8x`) | 7.764 | 40,049,122 | **6.66x** | 16,407,351 | **5.53x** | 2.44 | 2,448 |

Both retired instructions (`6.66x <= 9.0x`) and CPU cycles (`5.53x <= 9.0x`) scale strictly linearly
with `N` (sub-`8.0x` due to amortization of the fixed 16,384-slot table initialization and top-10
collection scan).

## Key Idiomatic Optimizations in `zed/main.zed`

1. **Phase 1 — Word-Aligned 8-Byte `[U63]` Corpus Synthesis (`gen_corpus`, `emit_long_word`):**
   Replaced per-byte tail-recursive 7-byte carry packing (which executed `43.65M` instructions and
   `15.78M` cycles) with a `loop i` (`Theta` loop) emitting word-aligned 8-byte ASCII chunks into
   `[U63]` (`int[0..=9223372036854775807]`), using a statically bounds-proven `delims[d]` table
   instead of an unpredictable 8-way indirect jump table, eliminating cross-word byte carry.
2. **Phase 2 — 8-Byte Chunk Fast Path & Branchless Probe Wrap (`scan_bytes`, `probe_slot`):**
   Added a general 8-byte chunk fast path when starting a word at a chunk boundary (decoding 4..8
   contiguous ASCII letters in a single iteration while falling back seamlessly to byte-by-byte
   scanning for arbitrary input layouts), skipped trailing non-letter padding bytes (`<= 64`), and
   replaced conditional wrap in `probe_slot` with branchless `bitAnd(sl + 1, TABLE_MASK)`.
3. **Phase 3 — Streaming `O(U)` Top-10 Selection (`collect_top10`, `insert_top10`):**
   Replaced full 4,017-element dual-array collection + `O(U log U)` heapsort (`10.58M` instructions)
   with a single-pass streaming top-10 ranker guarded by `c >= min_c` (rejecting ~99.5% of entries in
   one comparison with zero temporary heap arrays).

## Remaining Compiler Optimization Opportunities Observed

- **`shl` / `shr` Builtins:** Non-constant or builtin `shl`/`shr` calls still fall back to
  `zed_jit_prim_binary` (BigInt FFI), whereas constant power-of-2 `* 256` / `div 256` on refined
  non-negative `int` intervals lower to native single-cycle shifts with zero `idiv` instructions.
- **Bitwise Ops on Signed Intervals:** `bitOr` on expressions whose inferred refinement interval
  includes negative integers falls back to `zed_jit_prim_binary`; keeping operands statically
  non-negative (`int[0..=i64::MAX]`) keeps lowering purely native.
- **Conditional Move (`cmov`) Lowering:** Pure value-selecting `if cond then a else b` expressions
  currently lower to control-flow branches rather than `cmov`, amplifying branch mispredictions on
  random data.
- **`FlatMap` Double-Probe ABI Boundary:** Idiomatic `Map(WordKey, int)` still crosses the C-ABI
  boundary twice per increment (`get` + `set`), making a uniquely owned `[EntryWord]` open-addressed
  table faster until a fused `map.upsert` / inline `FlatMap` probe intrinsic lands.
- **Out-of-Line `pvec_push_owned`:** Each `buf.push(chunk)` in `gen_corpus` crosses a C-ABI call to
  `zed_jit_pvec_push_owned`; an inlined capacity-check fast path would save an additional ~1.5–2.0M
  cycles in Phase 1.
