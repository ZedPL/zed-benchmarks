# 4-Way Protobuf Core-0 Hardware-PMU Shootout — Round 4 Report

## Executive Summary

This report documents the **Round 4** Protobuf 4-way benchmark shootout and pure-Zed
optimization loop comparing **Google C++ `libprotobuf`** (`StockHeap` & `StockArena`),
**Wolaz C++** (`v1.0.2`), **Rust `buffa`** (`v0.9.2`, `owned` / `view` / `lazy`), and
**Pure Zed** compiled with latest `zedc` (`>= #182` with `bv_peephole`,
`const_map_lut`, `flat_else_field_chain`, `rc_liveness`, `hoist_cert`, and
`codec_fuse`).

Across all 5 `schema/bench.proto` workloads on pinned Core 0
(`taskset -c 0`, `ZED_BENCH_REQUIRE_PMU=1`, `ZED_RT_ASSERT_UNIQUE=1`, `20,000` base
iterations), Round 4 compiler gains plus targeted pure-Zed optimizations achieved
strict **`0.00 B/op` heap allocation across all 10/10 operations**, reduced stripped
`bench_zed` ELF size from `571,800 B` to **`567,704 B`** (`555 KiB`, smaller than
static Rust `buffa` at `610,448 B`), and delivered major instruction reductions:

- **`telemetry_flat` deserialize**: `30,418.1` (R3) -> `12,443.1` (R4 BEFORE) ->
  **`11,781.1` insns/op** (**`-61.3%`** vs R3, **`-5.3%`** vs R4 BEFORE).
- **`wide_selective_route` deserialize**: `5,944.1` (R3) -> `6,015.1` (R4 BEFORE) ->
  **`5,281.1` insns/op** (**`-11.2%`** vs R3, **`-12.2%`** vs R4 BEFORE). Zed now
  beats **Google Heap (`9,323.0`, `1.77x`)**, **Google Arena (`8,287.0`, `1.57x`)**,
  **Wolaz (`5,612.0`, `1.06x`)**, AND **Buffa Owned (`5,675.0`, `1.07x`)** at
  `0.00 B/op` heap.
- **`map_and_strings` deserialize**: `23,760.3` (R3) -> `22,417.3` (R4 BEFORE) ->
  **`20,941.3` insns/op** (**`-11.9%`** vs R3, **`-6.6%`** vs R4 BEFORE). Zed now
  beats both **Google Heap (`25,158.0`, `1.20x`)** AND **Google Arena (`22,783.1`,
  `1.09x`)** at `0.00 B/op` heap.
- **`packed_varints` serialize**: `150,294.5` (R3) -> `150,089.5` (R4 BEFORE) ->
  **`132,772.5` insns/op** (**`-11.7%`** vs R3, **`-11.5%`** vs R4 BEFORE).
- **`packed_varints` deserialize**: **`63,236.5` insns/op**, beating **Wolaz
  (`63,554.1`)** at `0.00 B/op` heap.
- **`deep_nested_tree` deserialize**: **`21,562.5` insns/op**, beating both **Google
  Heap (`32,409.3`, `1.50x`)** and **Google Arena (`23,380.1`, `1.08x`)** at
  `0.00 B/op` heap.
- **`wide_selective_route` serialize**: `27,936.1` (R3) -> `26,870.1` (R4 BEFORE) ->
  **`26,262.1` insns/op** (**`-6.0%`** vs R3, **`-2.3%`** vs R4 BEFORE).
- **`map_and_strings` serialize**: `42,022.2` (R3) -> `42,380.2` (R4 BEFORE) ->
  **`41,045.2` insns/op** (**`-2.3%`** vs R3, **`-3.2%`** vs R4 BEFORE).

## Pinned Core-0 Hardware-PMU Results (`taskset -c 0`, 20k Base Iters)

*Note: Hardware-PMU `RetiredInstructions/op` and `heap_bytes/op` are deterministic
architectural counts; wall-clock `ns/op` on a shared multi-tenant host varies with
scheduler preemption. All Zed cells allocate `0 B/op` heap.*

### Serialize (`RetiredInstructions/op`)

| Workload | G-Heap | G-Arena | Wolaz | Buffa-O | Buffa-V | Zed R4 Pre | Zed R4 Opt |
|----------|-------:|--------:|------:|--------:|--------:|-----------:|-----------:|
| `telemetry_flat` | 1,953 | 2,173 | 619 | 1,216 | 879 | 7,832 | **7,832** |
| `packed_varints` | 82,088 | 80,901 | 25,900 | 50,394 | 33,577 | 150,090 | **132,773** |
| `deep_nested_tree` | 28,170 | 19,133 | 3,717 | 12,550 | 5,638 | 35,383 | **35,383** |
| `wide_selective_route` | 11,060 | 10,010 | 2,043 | 4,149 | 2,464 | 26,870 | **26,262** |
| `map_and_strings` | 29,195 | 26,922 | 1,996 | 15,677 | 1,974 | 42,380 | **41,045** |

### Deserialize (`RetiredInstructions/op`)

| Workload | G-Heap | G-Arena | Wolaz | Buffa-O | Buffa-V | Zed R4 Pre | Zed R4 Opt |
|----------|-------:|--------:|------:|--------:|--------:|-----------:|-----------:|
| `telemetry_flat` | 3,229 | 3,451 | 3,102 | 2,626 | 2,134 | 12,443 | **11,781** |
| `packed_varints` | 43,160 | 41,974 | 63,554 | 32,448 | 35,403 | 63,237 | **63,237** |
| `deep_nested_tree` | 32,409 | 23,380 | 16,907 | 18,771 | 17,334 | 21,563 | **21,563** |
| `wide_selective_route` | 9,323 | 8,287 | 5,612 | 5,675 | 3,778 | 6,015 | **5,281** |
| `map_and_strings` | 25,158 | 22,783 | 14,384 | 16,418 | 10,574 | 22,417 | **20,941** |

### Heap Allocation per Operation (`B/op`, Serialize / Deserialize)

| Workload | G-Heap | G-Arena | Wolaz | Buffa-O | Buffa-V | Zed R4 |
|----------|-------:|--------:|------:|--------:|--------:|-------:|
| `telemetry_flat` | 108 / 95 | 44 / 31 | 0 / 0 | 32 / 32 | 0 / 0 | **0 / 0** |
| `packed_varints` | 24,544 / 24,544 | 0 / 0 | 0 / 0 | 6,144 / 14,396 | 0 / 6,144 | **0 / 0** |
| `deep_nested_tree` | 2,704 / 2,704 | 0 / 0 | 0 / 0 | 2,258 / 4,194 | 0 / 3,136 | **0 / 0** |
| `wide_selective_route` | 1,820 / 1,521 | 556 / 257 | 0 / 0 | 493 / 725 | 0 / 256 | **0 / 0** |
| `map_and_strings` | 1,946 / 1,637 | 522 / 213 | 0 / 0 | 1,071 / 1,559 | 0 / 864 | **0 / 0** |

## Pure-Zed Round 4 Optimizations Applied (`benchmarks/protobuf_3way/zed/`)

1. **Bounded Loop Induction in `dec_tel_lo` & `dec_tel_hi` (`zed/workloads.zed`)**:
   Added `&& step < 1048575` to the loop headers so `zedc` proves `i64` bounds on
   `step` without expanding module ZIR size (`telemetry_flat` decode `-5.3%`,
   `12,443.1 -> 11,781.1`).
2. **State-Packing & Bounded Loops in `map_and_strings` (`zed/workloads_map.zed`)**:
   Packed `title_h` + `sum_h` into `text_hs: U62` and `map_cnt` + `tag_cnt` +
   `tag_last` into `counts: U62`, reducing `dec_map` from 10 to 7 loop-carried
   variables; added `&& step < 1048575` to `dec_map_entry_hash`, `fold_tags`, and
   `dec_map`; and replaced countdown `while idx >= 0` loops with bounded forward
   `while i < len` loops in `enc_map` (`map_and_strings` decode `-6.6%`, encode
   `-3.2%`).
3. **Inline 2-Byte Tag/Skip Fast Path (`zed/workloads_wide.zed`)**:
   Inlined 2-byte tag decode and 2-byte varint skip in `dec_wide_selective` and
   nested `if wtype == WIRE_LEN` inside `else if fnum == 18`, eliminating redundant
   helper calls (`wide_selective_route` decode `-12.2%`, now beating Google Heap,
   Google Arena, Wolaz, and Buffa Owned).
4. **Bounded Forward Loop in Reverse Packed Encoder (`zed/wire_enc.zed`)**:
   Replaced `while idx >= 0` with `while i < vlen` (computing `idx = vlen - 1 - i`)
   in `rev_put_packed_varints`, eliminating an unbounded loop counter and one
   loop-carried variable (`packed_varints` serialize `-11.5%`, `150,089.5 ->
   132,772.5`; `pmu_scaling` linear ratio improved `4.82x -> 4.63x`).

## Disassembly Forensics: Remaining `zedc` Compiler / Runtime Gaps

Disassembling the unstripped release AOT binary (`bench_zed_sym`) via `objdump -d`
and `addr2line` pinpoints the exact compiler/runtime bottlenecks behind the remaining
gap vs. Wolaz/Buffa:

1. **Indirect Runtime Calls on `FlatVec<i64>.set` (`wire_enc.zed`)**:
   `rev_put_packed_varints` (`94` indirect `call *(%rip)`), `rev_put_bytes_at`
   (`74`), `rev_put_str_at` (`53`), and `rev_put_varint_at` (`39`) still emit
   indirect runtime calls for `buf.set(p, byte)` instead of inline
   `mov [data + idx*8], val` when `buf` is proven unique (`RC=1`). Lowering unique
   `FlatVec<i64>.set` inline is the single largest lever to close the 4-8x serialize
   gap.
2. **High-Arity Theta Unboxing (`workloads.zed:dec_tel_hi` / `zed_fn_26`)**:
   Despite Round 4 compiler improvements cutting `telemetry_flat` decode by `-61.3%`
   overall (`30.4k -> 11.8k`), `dec_tel_hi` still carries 15 loop variables and emits
   `119` indirect calls due to Theta unboxing arity limits.
3. **Whole-Module Optimizer Node Budget**:
   Expanding `workloads.zed` with extra inline branches in `dec_tel_lo`/`dec_tel_hi`
   exceeded the module-level optimizer node budget (`bench_zed` jumped from `571 KB`
   to `915 KB` and all 5 deserializers regressed ~4x). Per-function budgeting in
   `zedc` would allow selective inlining without triggering module-wide bailouts.

## Verification Gates Summary

- **Formatting & Static Checks**: `zedc fmt --check` (0 drift across all `.zed`
  files); `zedc check --deny-warnings --dot-assign` (0 errors/warnings across all
  entrypoints).
- **4-Way Differential Parity (`ZED_RT_ASSERT_UNIQUE=1`)**: `zed/kernel_parity.zed`
  verified `int:1462395538` identically across `--interp`, `--opt off`,
  `--opt release`, and stripped AOT ELF (`420,128 B`).
- **Core-0 PMU `1x -> 8x` Scaling (`ZED_BENCH_REQUIRE_PMU=1`)**:
  - `packed_encode_linear`: `4.63x` PASS (`<= 9.0x`)
  - `packed_decode_linear`: `7.86x` PASS (`<= 9.0x`)
  - `selective_skip_const`: `1.00x` PASS (`<= 1.5x` `O(1)`)
  - `neg_quadratic_pmu`: `REJECTED_FAIL_CLOSED` (exit 1)
  - `neg_alloc_pmu`: `REJECTED_FAIL_CLOSED` (exit 1)
- **Stripped ELF Sizes (all `< 1 MB`, `0` debug/RPATH/compiler symbols)**:
  `bench_zed` (`567,704 B`), `zed_kernel_parity` (`420,128 B`), `pmu_scaling`
  (`383,384 B`), `plot_protobuf_3way` (`346,400 B`), `neg_quadratic_pmu`
  (`297,368 B`), `neg_alloc_pmu` (`293,272 B`).
