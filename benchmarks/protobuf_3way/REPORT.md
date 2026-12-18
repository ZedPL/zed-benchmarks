# 4-Way Protobuf Core-0 Hardware-PMU Benchmark & Optimization Report

## Executive Summary

This report documents the reproducible 4-way Protobuf serialization and deserialization benchmark comparing **Google C++ `libprotobuf`** (`StockHeap` & `StockArena`), **Wolaz C++** (`v1.0.2`), **Rust `buffa`** (`v0.9.2`, `owned` / `view` / `lazy`), and **Pure Zed** compiled with latest `zedc` (`8dcfa221b`, including nested-record Theta SROA `#111`, 112-bit register SmallStr/SmallBytes slicing `#112`, Lemire fastmod/CMOV `#113`, runtime fast paths `#117`, and unconditional inline `FlatVec.len` + transitive loop-hot unboxed `emit_array_get_fast` `#119`).

Across all 5 `schema/bench.proto` workloads on pinned Core 0 (`taskset -c 0`, `ZED_BENCH_REQUIRE_PMU=1`, `20,000` base iterations), iterative pure-Zed optimizations reduced Zed deserialization retired instructions by **7.1% to 42.9%** relative to the prior `90b7d4a71` baseline with **zero regressions on any of the 10 serialize/deserialize cells** and **strict `0.00 B/op` heap allocation across all 10/10 operations**:

- **`deep_nested_tree` deserialize**: `37,752` (`90b7d4a71`) -> `28,056.5` (`8dcfa221b`) -> **`21,562.5` insns/op** (**`-42.9%`** vs `90b7d4a71`, **`-23.1%`** vs `8dcfa221b`). Zed now beats both **Google Heap (`32,409.3`, `1.50x` faster)** and **Google Arena (`23,380.1`, `1.08x` faster)** at `0.00 B/op` heap.
- **`wide_selective_route` deserialize**: `8,200` -> **`5,944.1` insns/op** (**`-27.5%`**). Zed beats **Google Heap (`9,323.0`, `1.57x` faster)** and **Google Arena (`8,287.0`, `1.39x` faster)**, closing within 5.9% of Wolaz (`5,612.0`) and 4.7% of Buffa Owned (`5,675.0`).
- **`map_and_strings` deserialize**: `33,071` -> `32,869.3` -> **`23,760.3` insns/op** (**`-28.2%`**). Zed now beats **Google Heap (`25,158.0`, `1.06x` faster)** and is within 4.3% of Google Arena (`22,783.1`).
- **`packed_varints` deserialize**: `83,061` -> `83,058.5` -> **`63,214.5` insns/op** (**`-23.9%`**), beating **Wolaz (`63,554.1`)** at `0.00 B/op` heap.
- **`telemetry_flat` deserialize**: `32,738` -> `32,736.1` -> **`30,418.1` insns/op** (**`-7.1%`**).

---

## Pinned Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1 taskset -c 0`, 20k Base Iters)

*Note: On a shared multi-tenant host, wall-clock `ns/op` is subject to scheduler preemption, whereas hardware-PMU `RetiredInstructions/op` and `heap_bytes/op` are deterministic architectural counts.*

### Serialize (`RetiredInstructions/op` / Heap `B/op`)

| Workload | Wire B | Checksum | Google Heap | Google Arena | Wolaz Warm | Buffa Owned | Buffa View | Zed (`90b7d4a71`) | Zed (`8dcfa221b` Opt) |
|----------|-------:|---------:|------------:|-------------:|-----------:|------------:|-----------:|------------------:|----------------------:|
| `telemetry_flat` | 129 | `1858438902` | `1,953.1` / `108 B` | `2,173.0` / `44 B` | `619.0` / `0 B` | `1,216.0` / `32 B` | `879.0` / `0 B` | `7,860` / `0 B` | **`7,859.1`** / `0 B` |
| `packed_varints` | 2509 | `2029532451` | `82,088.0` / `24,544 B` | `80,901.1` / `0 B` | `25,900.0` / `0 B` | `50,394.1` / `6,144 B` | `33,577.1` / `0 B` | `152,250` / `0 B` | **`150,294.5`** / `0 B` |
| `deep_nested_tree` | 394 | `2118477131` | `28,170.1` / `2,704 B` | `19,133.1` / `0 B` | `3,717.0` / `0 B` | `12,549.7` / `2,258 B` | `5,638.1` / `0 B` | `35,761` / `0 B` | **`35,132.5`** / `0 B` |
| `wide_selective_route` | 420 | `1724868095` | `11,060.0` / `1,820 B` | `10,010.0` / `556 B` | `2,043.0` / `0 B` | `4,149.0` / `493 B` | `2,464.0` / `0 B` | `31,129` / `0 B` | **`27,936.1`** / `0 B` |
| `map_and_strings` | 404 | `553560104` | `29,194.7` / `1,946 B` | `26,922.2` / `522 B` | `1,996.0` / `0 B` | `15,676.7` / `1,071 B` | `1,974.0` / `0 B` | `43,762` / `0 B` | **`42,022.2`** / `0 B` |

### Deserialize (`RetiredInstructions/op` / Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz (Lazy) | Buffa Owned | Buffa View | Buffa Lazy | Zed (`90b7d4a71`) | Zed (`8dcfa221b` Opt) | Zed Delta vs `90b7d4a71` |
|----------|------------:|-------------:|-------------:|------------:|-----------:|-----------:|------------------:|----------------------:|-------------------------:|
| `telemetry_flat` | `3,229.0` / `95 B` | `3,451.0` / `31 B` | `3,102.0` / `0 B` | `2,626.0` / `32 B` | `2,134.0` / `0 B` | `2,101.0` / `0 B` | `32,738` / `0 B` | **`30,418.1`** / `0 B` | `-7.1%` |
| `packed_varints` | `43,160.0` / `24,544 B` | `41,974.1` / `0 B` | `63,554.1` / `0 B` | `32,448.1` / `14,396 B` | `35,403.1` / `6,144 B` | `35,415.1` / `6,144 B` | `83,061` / `0 B` | **`63,214.5`** / `0 B` | **`-23.9%`** |
| `deep_nested_tree` | `32,409.3` / `2,704 B` | `23,380.1` / `0 B` | `16,907.0` / `0 B` | `18,771.1` / `4,194 B` | `17,334.1` / `3,136 B` | `16,112.1` / `960 B` | `37,752` / `0 B` | **`21,562.5`** / `0 B` | **`-42.9%`** |
| `wide_selective_route` | `9,323.0` / `1,521 B` | `8,287.0` / `257 B` | `5,612.0` / `0 B` | `5,675.0` / `725 B` | `3,778.0` / `256 B` | `3,675.0` / `256 B` | `8,200` / `0 B` | **`5,944.1`** / `0 B` | **`-27.5%`** |
| `map_and_strings` | `25,158.0` / `1,637 B` | `22,783.1` / `213 B` | `14,384.0` / `0 B` | `16,417.5` / `1,559 B` | `10,574.0` / `864 B` | `10,444.0` / `864 B` | `33,071` / `0 B` | **`23,760.3`** / `0 B` | **`-28.2%`** |

---

## Pure-Zed Optimizations Applied (`benchmarks/protobuf_3way/zed/`)

1. **Unboxed `chk_mix` & `t_chk_mix` (`zed/wire.zed`, `zed/tree_workload.zed`)**: Annotated branch intermediates (`v: M31`, `pv: U62 = max(val, 0)`, `av: U62 = min(max(0 - val, 0), MASK_U62)`) so `zedc` proves `i64` bounds on both signed branches and eliminates boxed integer arithmetic.
2. **Zero-Overhead Slice Hashing (`zed/wire.zed`)**: Rewrote `chk_hash_slice` to iterate `loop i { while i < n; ... }` with `n: Pos = max(end - start, 0)` instead of maintaining a redundant loop-carried `idx` alongside an unbounded `step` counter (`map_and_strings` decode `-27.7%`).
3. **2–3 Byte Inline Varint Fast Paths & Bounded Fallback Loops (`zed/wire.zed`)**: Added inline 2-byte (`< 16384`) and 3-byte (`< 2097152`) fast paths in `dec_varint_u42`, a 2-byte fast path in `dec_len_span`, and bounded `&& step < 10` on fallback loops so 1–3 byte tags, lengths, and varints avoid loop setup entirely.
4. **Bounded Loop Counters on Low-Arity Hot Decoders (`zed/workloads.zed`, `zed/workloads_wide.zed`, `zed/tree_workload.zed`)**: Added `&& step < 1048575` (and `&& vi < 10` on inner multibyte varint loops) in `fold_packed_span`, `dec_packed`, `sum_packed_span`, `dec_wide_selective`, and all tree level decoders (`dec_l5`..`dec_tree`). This eliminates boxed `step` increments inside tight decode loops (`packed_varints` `-23.9%`, `deep_nested_tree` `-23.1%`, `wide_selective_route` `-17.2%` on top of `wire.zed`).
5. **Chart & Baseline Sync (`zed/plot_protobuf_3way.zed`, `charts/protobuf_3way.svg`, `results/protobuf_3way_baseline.json`)**: Updated all 4-way values and regenerated `charts/protobuf_3way.svg` strictly via pure Zed (`zed/plot_protobuf_3way.zed`, zero Python/matplotlib).

---

## Disassembly Forensics: Remaining `zedc` Compiler / Codegen Gaps

Disassembling the unstripped release AOT binary (`bench_zed_sym`, `zedc 8dcfa221b`) via `objdump -d` + `addr2line` pinpoints why Zed still trails Wolaz/Buffa on serialize and `telemetry_flat`/`packed_varints` deserialize despite `0.00 B/op` heap:

| Symbol | Source Function | Static Insns | Indirect Runtime Calls (`call *(%rip)`) | Primary Compiler Bottleneck |
|--------|-----------------|-------------:|----------------------------------------:|-----------------------------|
| `zed_fn_26` | `workloads.zed:dec_tel_hi` | `3,813` | **`227`** | High-arity Theta loop (14 loop-carried vars) falls back to boxed `zed_jit_*` calls |
| `zed_fn_71` | `workloads_map.zed:dec_map` | `2,985` | **`154`** | High-arity Theta loop (9 loop-carried vars) triggers boxed `zed_jit_*` calls |
| `zed_fn_23` | `wire_enc.zed:rev_put_packed_varints` | `3,069` | **`94`** | `buf.set(p, byte)` inside multi-branch reverse encoder emits indirect runtime calls instead of raw `mov [base + idx*8], val` |
| `zed_fn_20` | `wire_enc.zed:rev_put_str_at` | `1,961` | **`53`** | Per-byte `buf.set` + `s.byte_at` loop lacks contiguous bulk-copy / raw-slice write lowering |
| `zed_fn_17` | `wire_enc.zed:rev_put_varint_at` | `1,242` | **`39`** | Per-byte `buf.set` emits guarded indirect runtime calls on every varint byte |
| `zed_fn_49` | `workloads.zed:dec_tel_lo` | `898` | **`29`** | `TelemetryFlat` split into 2 passes (`dec_tel_lo` + `dec_tel_hi`) to stay below Theta arity limits |
| `zed_fn_66` | `workloads_wide.zed:dec_wide_selective` | `863` | **`26`** | Tag dispatch + skip helper calls |
| `zed_fn_27` | `workloads.zed:fold_packed_span` | `569` | **`20`** | Remaining `buf[pos]` / fallback varint path indirect checks; lacks tail-sentinel BCE hoisting (`buf[end-1] < 0x80`) |

### Concrete `zedc` Follow-Up Opportunities Identified
1. **Unboxed Inline `FlatVec.set` Fast Path (Closes 4–8x Serialize Gap)**: `rev_put_packed_varints` (`94` indirect calls), `rev_put_str_at` (`53`), and `rev_put_varint_at` (`39`) spend most of their retired instructions crossing the C-ABI boundary for `buf.set(p, byte)` even when `buf` is proven unique (`RC=1`) and `FlatVec<i64>`. Lowering unique `FlatVec<i64>.set` to a 3-instruction inline bounds check + `mov [data + idx*8], val` (mirroring `#119`'s unboxed `emit_array_get_fast`) will cut `packed_varints` serialize (`150k`) and `telemetry_flat` serialize (`7.8k`) by an estimated 4–6x.
2. **High-Arity Theta Unboxing (`dec_tel_hi` `227` indirect calls, `dec_map` `154` indirect calls)**: Loops with `>= 9` scalar loop-carried state variables currently spill out of unboxed `i64` Theta lowering into boxed `zed_jit_*` calls. Raising the scalar Theta unbox cap (and allowing single-pass `TelemetryFlat` decode) directly addresses the remaining `telemetry_flat` (`30.4k` vs Buffa `2.1k`) and `map_and_strings` (`23.7k` vs Buffa `10.4k`) gaps.
3. **Cranelift Verifier Bug on Deeply Nested `if/else` Returning Owned `ByteBuf`**: Unrolling `rev_put_fixed64_at` / `rev_wrap_len_at` with nested `if` chains returning owned `ByteBuf` values triggered `cranelift backend error: Compilation error: Verifier errors`, preventing source-level unrolling of `wire_enc.zed` until fixed in `zed-codegen`.
4. **FFI Runtime Size Budget on `interop_zed`**: Under `zedc 8dcfa221b`, all pure-Zed benchmark/parity/PMU/chart stripped ELFs remain well under `1 MB` (`bench_zed`: `514,616 B`, `zed_kernel_parity`: `399,648 B`, `pmu_scaling`: `326,040 B`, `plot_protobuf_3way`: `325,920 B`, `neg_*_pmu`: `240,024 B`), whereas `interop_cli.zed` (which imports `@foreign("c", ...)` POSIX file I/O in `host_io.zed`) grew to `1,128,864 B` (`> 999,999 B` budget) due to the combined FFI runtime + `#119` inline fast-path expansion across all 10 codecs; 60/60 wire interop was verified cleanly via `zedc run --opt release zed/interop_cli.zed`.
