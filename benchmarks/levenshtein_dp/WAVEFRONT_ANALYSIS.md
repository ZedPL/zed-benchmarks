# `levenshtein_dp` — Wavefront DP Lowering Analysis (`zedc` 0.1.0)

What `zedc build --dot-assign --opt speed` currently emits for the edit-distance recurrence

`D[i][j] = min(D[i-1][j] + 1, D[i][j-1] + 1, D[i-1][j-1] + (a[i-1] != b[j-1]))`, `D[i][0] = i`, `D[0][j] = j`

what the wavefront machinery already does well, and the concrete compiler/lowerer work needed to reach C.
Source paths are relative to the `ZedPL/zedc` repository (`crates/...`). Measurements reflect `ZedPL/zedc` commit
`f80c6ee84` (AMD Ryzen 9 5950X, one pinned core, shared host). Fix estimates are derived from per-cell instruction
attribution (`perf record`, callgrind, CLIF); they have not been prototyped.

## 1. Three Zed Formulations (all bit-identical to C)

| File | Form | Compiles? |
| --- | --- | --- |
| [`zed/main.zed`](zed/main.zed) (suite entry) | Rows as generations: `row'` (gen `i + 1`) defined from `row` (gen `i`); inner `loop j` carries `left'` | ✅ |
| [`variants/zed_family_2d.zed`](variants/zed_family_2d.zed) | Literal 2D indexed family `d[i in 1..=m][j in 1..=n] = ... with d[0][j in 0..=n] = j, d[i in 1..=m][0] = i;` | ✅ |
| [`variants/zed_rows_tailrec.zed`](variants/zed_rows_tailrec.zed) | Hand-lowered target: one `RC=1` row, in-place `.set`, carried `diag`, zero-frame tail calls | ✅ |
| *(not shipped)* row family inside a `loop` body: `cur[j in 1..=n] = ... cur[j - 1] ... with cur[0] = i + 1; row' = cur;` | Per-generation 1D family | ❌ `staging error: ZIR elaboration failed: unresolved binding` (§5) |

Why the suite entry is the generation form, not the literal 2D family: the family costs ~110 B/cell and ~1.6 µs/cell
today, so at `bench_n = 8000` (`4.8e7` cells) it would need ~5 GiB and ~80 s. The generation form is the same
recurrence with the `i` axis as Zed's `Gen -> [Cost]` clock. It runs in `O(min(m, n))` memory and still tracks
loop-lowering improvements directly. The family variant gives identical output at any `N` and is the wavefront-planner target.

## 2. Measured Cost Ladder (`N = 1000`: `m = 1000`, `n = 750`, `7.5e5` cells, one pinned core, `perf stat`)

| Implementation | ns/cell | Retired insns/cell | Cycles/cell | IPC | Runtime helper calls/cell | Peak RSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| GCC `-O3 -march=native -flto` C, single row ([`c/main.c`](c/main.c)) | **1.4** | **15** | 5.2 | 2.9 | 0 | 2.2 MiB |
| Zed hand-lowered tail-rec (`zed_rows_tailrec`) | 134 | 1,884 | 606 | 3.1 | 6 | 1.9 MiB |
| Zed generation form (`zed/main.zed`) | 544 | 7,637 | 2,469 | 3.1 | ≈18 | 2.0 MiB |
| Zed 2D indexed family (`zed_family_2d`) | 1,625 | 21,965 | 7,182 | 3.1 | ≈39 | 84 MiB (**≈110 B/cell**) |

- The per-cell cost is flat in `n` for the `O(n)` forms: at `N = 2000`, the generation form costs 7,711 insns/cell
  and tail-rec 1,948. The family's RSS grows as `m * n`: 331 MiB at `N = 2000`.
- **IPC is ≈3.1 in every Zed form.** The gap to C is entirely instruction count (generic runtime helpers), not cache
  misses.
- In tail-rec, only ≈83 of the ≈1,900 insns/cell are compiled Zed code. The rest is runtime helpers.
- **`ZED_THREADS` is read nowhere** in the runtime. The only worker override is `ZED_RT_WORKERS`
  (`zed-rt/src/par_fold_rt.rs:28`), and it applies to parallel folds only. All forms use exactly 1 CPU at any `k`:
  `task-clock / wall = 1.02` at `k = 4` in `scripts/run_scaling_1to16.py`.

## 3. What Already Works Well

1. **Hyperplane certification is correct.** For the 2D family, the checker derives dependence vectors
   `(1,0), (0,1), (1,1)` and rejects the normals `(1,0)` and `(0,1)`. It **certifies `n = (1,1)`, i.e. `w(i,j) = i + j`**,
   the anti-diagonal wavefront. Call chain: `zed-check/src/gen/indexed_bounds_md.rs:check_md_wavefront` (L116) →
   `gen/hyperplane.rs:solve_hyperplane_wavefront` (L49) → `extract_2d_normal` (L156).
2. **Boundary coverage is checked.** The `with d[0][j in 0..=n] = j, d[i in 1..=m][0] = i` clauses are proven to
   cover every self-read below the domain. The reads `d[i-1][·]` and `d[·][j-1]` are accepted with no runtime
   sentinel.
3. **All three forms are bit-identical** to C/C++/Rust/Go/Java/Julia/Python at every tested `N`
   (4, 1000, 2000, 3001, 8000), and stripped ELFs are ≈500 KiB.
4. **`O(min(m, n))` memory for generation-based recurrences.** Rows as generations keep exactly two rows live.
   Reading the outer generation variable `row` inside the nested `loop j` is a borrowed loop-invariant: there is
   **no per-cell RC or copying** on it, and it is dropped once per row.
5. **Perceus in-place `.set` works in the tail-rec form.** `row.set(j, v) else #outOfBounds -> []` lowers to
   `pvec_set_restitute` (restitute=1, no copies), bounded params like `j: int[1..=100001]` are native `i64`, and
   there are 0 `prim_binary` calls.
6. **The wavefront runtime exists.**
   - `zed-rt/src/abi_gen_wave.rs` exports `zed_rt_wavefront_hyperplane_run` (L138), `..._grid_2d_run` (L203),
     `..._stencil_1d_run` (L303) and `..._edit_distance` (L372).
   - These run on the heartbeat work-stealing scheduler with 16×16 skew tiles (`plan_wavefront_skew_2d`).
   - Codegen declares and anchors the symbols (`zed-codegen/src/ssa_gen_rt.rs:110`, `rt_archive_src.rs:257`).

## 4. Bottlenecks: What Does *Not* Fire Automatically

| Optimization | Status | Where the wiring stops |
| --- | --- | --- |
| Anti-diagonal skewing / parallel wavefront | ❌ | The checker's `(1,1)` witness is **discarded**: `HyperplaneOutcome::Acyclic(_) => true` (`indexed_bounds_md.rs:126`). `IndexedDefPlan` has no schedule field. Codegen re-derives a **row-major** `(i asc, j asc)` nest (`elab/lower_local_decl/indexed_sched.rs:derive_indexed_axis_schedule` L23 → `hyperplane.rs:solve_signed_axis_schedule` L290). `gen_ops.wf_*` are never called from emitted code. `exec_edit_distance_jit` / `exec_wavefront_hyperplane_jit` are reached only from tests. `zed-driver/src/ddg_emit_tier3.rs:404-408` hard-codes the witness `(1,1)` for certificates only. |
| Tiling / slicing | ❌ | `HyperplaneWavefrontTiling` exists only as a strategy-catalog ID (`zed-opt/src/strategy/opt_plan.rs:117-126`). The GPU placement in `middle_end/vector_par_pass.rs:110` is dropped apart from counters. |
| `O(min(m, n))` ring-buffer row reuse for families | ❌ | `ThetaRetentionSpec::{InPlaceZero, FixedRing, ...}` (`zed-zir/src/theta.rs:59`) is built only for `loop` generation variables. Family Thetas get `emit_theta` with **no theta plan and no retention spec** (`indexed.rs:234`). The runtime grid is also dense `O(mn)` (`zed-rt/src/wavefront_grid.rs:440`). |
| Dense array lowering of bounded families | ❌ | `indexed.rs:emit_zir_nested_map_set` (L287-336) builds a **nested persistent AVL `Map(int, Map(int, int))`** with `MapContains` + `MapGet` + 2× `MapSet` per cell. The inner row comes from an *owned* `MapGet` while the outer map still holds it, so both sets **path-copy**: 8.4 `malloc` + 8.4 `free` per cell. Each read `d[i-1][j]` is two chained `MapGet` calls. |
| Unboxed family axes / loop index | ❌ | Family axes are typed `int[lo..]` (`gen/widen.rs:classify_indexed_axis` L246). The implicit `loop j` index is `int[0..]` (`gen/loop_check.rs:125`), and the carried `t` is a bare `Int` (`elab/lower_gen_plan.rs:473`). Every `i-1`, `j+1`, `min`, `j < n` is a generic `zed_jit_prim_binary` call: 13/cell in the family (≈132 insns each), 3/cell in the generation form. |
| Unboxed loop-carried state | ❌ | Every `loop` packs its generation variables (`.out`, `.left`) into one heap `Array` state (`lower_gen_plan.rs:467 build_loop_carried_facts`), which costs 2 gets + 2 sets per cell. `out` is still held by that state array during `out.push(v)` (reuse deferred by `zed-zir/src/rc_reuse.rs:352 pair_region_reuse`). That forces `clone_node_append` on every cell, ≈2,100 insns/cell. |
| Inline element access / bounds elision | ❌ | Each `xs[i]` is an out-of-line `zed_jit_array_get_owned` call (`zed-codegen/src/rt_shims.rs:345`) costing ≈300 insns: atom re-validation (`propagate_borrowed_atoms`, `user_atom_id_of`), a 4-way `pam_seq_get → pvec_get → array_get → tuple_get` cascade, a trie walk, and `inc_rc`. `bounds_elided = 0`. |

Hot inner-loop CLIF of the 2D family (`zedc inspect --emit clif --fn edit_table`, helper names annotated):

```text
v188, v189 = call fn33(v0, 2 /*Sub*/, 0, v167, v168, 2, 1)   ; prim_binary  i-1   (boxed i)
v191, v192 = call fn34(v0, 0, v181, v182, v188, v189)        ; pmap_get     d[i-1]
v194, v195 = call fn36(v0, 0, v191, v192, v179, v180)        ; pmap_get     d[i-1][j]
v200, v201 = call fn38(v0, 1 /*Add*/, 0, v194, v195, 2, 1)   ; prim_binary  +1
...           d[i][j-1], d[i-1][j-1]: 4 more prim_binary + 3 pmap_get; a[i-1], b[j-1]: array_get + user_atom_id
v336, v337 = call fn78(v0, 0, v330, v331, v179, v180, ...)   ; pmap_set     row_i[j] = v  (path copy)
v339, v340 = call fn80(v0, 0, v181, v182, v167, v168, ...)   ; pmap_set     d[i] = row_i' (path copy)
v345, v346 = call fn81(v0, 1 /*Add*/, 0, v179, v180, 2, 1)   ; prim_binary  j+1
v350, v351 = call fn83(v0, 12 /*Le*/, 0, v345, v346, 2, v6)  ; prim_binary  j <= n
```

Top self-time symbols for the family: `tree_find` 7.6%, `zed_jit_prim_binary` 7.6%, `alloc_pmap_node_ptr_owned` 6.8%,
`tree_wrapper_insert` 6.4%, the iterative dropper ≈16%. The compiled Zed function itself is **2.1%**.

Where the generation form's extra ≈5,700 insns/cell over tail-rec go:

| Cause | Insns/cell |
| --- | ---: |
| Non-unique `pvec_push` (tail clone + iterative drop of the old tail) | ≈2,100 |
| Loop-state array pack/unpack (2× `array_get` + 2× `pvec_set` + atom checks) | ≈1,500 |
| Remaining RC traffic and `propagate_borrowed_atoms` | ≈1,000 |
| Boxed loop index `j` (3× `prim_binary` + RC) | ≈600 |
| Third element read (`row[j]` + `row[j+1]` instead of a carried `diag`) | ≈300 |

## 5. Front-End Bug: Indexed Family Inside a `loop` Body

`zed-check/src/elab/lower_gen_parse.rs:step_parse_loop_stmt` (L179-221) drops `Stmt::IndexedDef` into its catch-all
`_ => {}` at **L219**.

- The planner still reserves a step-local slot for `cur` (`zed-syntax/src/ast/gen_walk.rs:312`), but nothing ever
  lowers or binds it (`lower_gen_body.rs:step_start_level` L283-291).
- The use in `row' = cur` therefore fails in `elab/corpus_helpers.rs:lower_zir_prelude_name` (L135) with
  `ElabError::UnresolvedBinding`.
- Ordinary blocks are fine: they route through `lower_expr_enter.rs:exec_stmt` L478 → `exec_zir_indexed_def`.
- **Fix:**
  1. Add an `Indexed` step-local kind in `step_parse_loop_stmt`.
  2. Lower it via `exec_zir_indexed_def` in `step_next_item`.
  3. Add its dependencies to `topo_sort_step_items`.
- Until then, a fail-closed diagnostic at L219 would beat the current staging error.

## 6. Prioritized Wavefront-Lowering Work (expected impact from the per-cell attribution above)

1. **Pass loop generation variables as separate Theta params** when the loop has no checkpoint, `::frames` or
   lookback, instead of one packed state array.
   - Where: `lower_gen_plan.rs:467`, `loop_guards.rs:113-167`, `lower_gen/finish_ops.rs:415-426`,
     `lower_gen_finish.rs:94-127`.
   - Impact: removes the state get/set traffic and makes `out` unique, so the push happens in place. Generation form
     **≈550 → ≈140 ns/cell** (tail-rec parity) with no source changes.
   - Stop-gap: treat COW mutators as reuse barriers in `zed-zir/src/rc_reuse.rs`, or build the state as a `Tuple`
     so `DismantleTake` moves `out` out at `RC=1`. Saves ≈2,100 insns/cell.
2. **Give loop indices and family axes bounded domains.**
   - Loop indices: `[0, max_steps]` from `gen/presburger.rs` `StepCountKind::Presburger`, applied to carried
     `t`/`next_t`.
   - Family axes: `int[lo..=hi]` from the range-bound type, in `gen/widen.rs:246`.
   - Impact: native `i64` arithmetic (the `ssa_prim.rs` fast path) instead of `prim_binary`. Saves ≈600 insns/cell
     (generation form) and ≈1,700 insns/cell (family).
3. **Inline element access for unboxed `[int[a..b]]`.** **This is the biggest single lever.**
   - Where: `zed-codegen/src/ssa_coll.rs:108 emit_array_get`, `ssa_restitute_ops.rs:195`.
   - What:
     - an inline trie walk, or better, a flat `i64` buffer chosen in `zed-zir` representation selection;
     - skip atom re-validation when type facts exclude atoms;
     - use range facts (`j <= n < row.len`) to elide bounds checks.
   - Impact: tail-rec **≈1,900 → ≈30–60 insns/cell (~10 ns/cell)**.
4. **Interim helper diet** (if item 3 slips): a typed `array_get_i64` helper without the 4-way cascade or atom
   propagation, plus LTO/inlining of `Word::from_raw_parts` and `atom_payload_parts` in the AOT runtime archive.
   Roughly 2–3× on today's helper-bound forms.
5. **Dense row-major lowering of bounded families, wired to the certified schedule.**
   - What: in `elab/lower_local_decl/indexed.rs:lower_zir_local_indexed_def`, when every axis is a bounded integer
     range, emit `ArrayMake(Π(hi - lo + 1))` + `ArrayGet`/`ArraySet` at `i * (n + 1) + j` instead of nested maps.
     Keep the `(1,1)` normal in `IndexedDefPlan` rather than discarding it at `indexed_bounds_md.rs:126`.
   - Impact: family **≈22,000 → ≈2,000 insns/cell** and **110 → 8 B/cell**, even before item 3.
   - Interim: extract the inner row before `MapSet` so it is unique and updated in place.
6. **Retention windows for families.**
   - What: when the outer-axis lag is 1 and post-construction reads touch only the last row and column, attach
     `ThetaRetentionSpec::FixedRing(2)` (or `InPlaceZero` plus a carried `diag` scalar) to the family's outer Theta
     (`indexed.rs:234`, reusing `gen/retention.rs`), and fold `D[i][n]` during construction.
   - Impact: memory **`O(mn)` → `O(min(m, n))`** (331 MiB → ~16 KiB at `N = 2000`).
7. **Automatic wavefront execution.**
   - What: recognize 2-axis Theta nests whose constant deps are `{(1,0), (0,1), (1,1)}` from the *real* checker
     witness, and emit `gen_ops.wf_grid_2d_run` (`zed-rt/src/abi_gen_wave.rs:203`) with a cell or tile callback.
     The callback builders `loop_gen_ir.rs:421` / `loop_gen_emit.rs:134` exist but are test-only today. Honour a
     worker env var (`ZED_THREADS` / `ZED_RT_WORKERS`).
   - Prerequisites: items 3 + 5. Per-cell callbacks would swamp the gain, so use **tile** callbacks running the
     scalar single-row kernel, and switch the runtime grid to tile-boundary storage (below) so it stays `O(n)`.
8. **Fix §5** so the natural "row family per generation" form compiles. With items 1, 2, 3 and 5 it lowers to the
   single-row dense loop.

Expected cumulative effect:
- Items 1 + 2 bring the generation form to ~140 ns/cell.
- Item 3 (+4) brings every form to ~5–15 ns/cell.
- Items 5 + 6 bring the literal 2D family to the same level with `O(n)` memory.
- Matching scalar C (~1.4 ns/cell, 15 insns/cell) further needs a dense unboxed `i32`/`i64` row with no RC in the
  loop.
- Item 7 is the only route *past* single-core C.

## 7. Parallel Reference: What Item 7 Should Produce

[`variants/c_wavefront_omp.c`](variants/c_wavefront_omp.c) is the target shape for the 2D family:
- `R × C` tiles (default 256×256) scheduled along tile anti-diagonals `w = I + J`, with one barrier per diagonal.
- A scalar single-row kernel on a cache-resident buffer inside each tile.
- `O((m/R)·n + (n/C)·m)` boundary storage, where every boundary cell has exactly one writer tile.
- Bit-identical across 1/2/4/8 threads and tile sizes 37/256/1000.
- Not part of the single-threaded 9×8 suite.

| `N = 16000` (`1.92e8` cells) | Scalar C | OMP 1 thr | OMP 2 thr | OMP 4 thr | OMP 8 thr |
| --- | ---: | ---: | ---: | ---: | ---: |
| Wall (s) | 0.21 | 0.21 | 0.11 | 0.05 | 0.03 |

The 8-thread figure is the best of 3 runs; the host was shared, and contended runs were noisier.

## 8. Reproduce

```bash
ZEDC=${ZEDC:-zedc}
B=build/levenshtein_dp; mkdir -p "$B"
for v in zed/main variants/zed_family_2d variants/zed_rows_tailrec; do
  "$ZEDC" build --dot-assign --strip --no-dwarf --opt speed -o "$B/$(basename $v)" benchmarks/levenshtein_dp/$v.zed
done
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 benchmarks/levenshtein_dp/c/main.c -o "$B/c"
for b in c main zed_rows_tailrec zed_family_2d; do
  taskset -c 2 perf stat -e instructions:u,cycles:u -- "$B/$b" 1000
done
"$ZEDC" inspect --emit clif --fn edit_table benchmarks/levenshtein_dp/variants/zed_family_2d.zed
"$ZEDC" inspect --emit clif --fn edit_rows benchmarks/levenshtein_dp/zed/main.zed
"$ZEDC" mem --help       # Perceus dup/drop/reuse/restitute counts per function
```

## 9. Tiled Wavefront `ZED_THREADS=1..16` Scaling Harness

With the tiled `R × C` parallel anti-diagonal wavefront runtime and unified `ZED_THREADS` / `ZED_RT_WORKERS` worker control (`ZedPL/zedc` commit `f0ef799`), `scripts/run_scaling_1to16.py` directly supports sweeping `ZED_THREADS=k` across SMT-free physical cores for both the default `zed/main.zed` and any `variants/` source via `--variant`:

```bash
# Sweep the literal 2D indexed-family wavefront target across 1..16 physical cores
python3 scripts/run_scaling_1to16.py \
  --benches levenshtein_dp --lang zed --variant zed_family_2d \
  --cores 1,2,4,8,12,16 --mode bench --warmup 1 --samples 3 \
  --out results/scaling_levenshtein_w7.json --report results/SCALING_LEVENSHTEIN_W7.md

# Sweep the hand-lowered single-row tailrec variant or OpenMP C parallel reference
python3 scripts/run_scaling_1to16.py \
  --benches levenshtein_dp --lang zed --variant zed_rows_tailrec --cores 1,2,4,8,12,16
python3 scripts/run_scaling_1to16.py \
  --benches levenshtein_dp --lang c --variant c_wavefront_omp --cores 1,2,4,8,12,16

# Dry-run topology, SMT-conflict, and ZED_THREADS=k command check
python3 scripts/run_scaling_1to16.py \
  --benches levenshtein_dp --lang zed --variant zed_family_2d --cores 1,2,4,8 --dry-run
```

For single-core cross-language parity (`scripts/run_bench.py`), the harness now defaults to `--threads 1` (setting `ZED_THREADS=1` and `ZED_RT_WORKERS=1` across wall, warm, RSS, and PMU runs) so automatic host parallelism never oversubscribes a single pinned core.
