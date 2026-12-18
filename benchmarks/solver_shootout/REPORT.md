# Solver-Class Parity Shootout (`benchmarks/solver_shootout`)

Implements `DOCS/TODO §10.4` — four clean, hardware-agnostic pure-Zed combinatorial and numerical
solvers paired with bit-identical idiomatic C11 (`-O3 -march=native`) references, a Core-0
hardware-PMU runner (`pmu_run.c`), `1x -> 8x` asymptotic scaling checks, fail-closed negative
controls (`neg_controls.zed`), and a compiler-pushdown gap catalog for `zedc`.

## 1. Workloads & Capability Isolation

All four pure-Zed solver modules (`util.zed`, `w1_cdcl_sat.zed`, `w2_nqueens.zed`,
`w3_dlx_sudoku.zed`, `w4_simplex_lp.zed`) hold **zero ambient capabilities** (`zed/zed.manifest`
grants `stdio` exclusively to `main` and `neg_controls`):

1. **`w1_cdcl_sat`** — 3-SAT CDCL solver (`10` vars, `24` initial clauses, up to `64` clauses
   with unit propagation, conflict-clause learning, and non-chronological backjumping across a
   deterministic SAT/UNSAT/mixed 3-SAT suite).
2. **`w2_nqueens`** — Bit-parallel N-Queens (`N = 11`, `2,680` solutions and `166,926` DFS nodes
   per repetition using bitwise `(cols, diag1, diag2)` masks with zero heap allocation).
3. **`w3_dlx_sudoku`** — Knuth Dancing Links (Algorithm X) exact-cover 9x9 Sudoku solver (`324`
   constraint columns, MRV column selection, doubly-linked `cover`/`uncover` over 4 hard puzzles).
4. **`w4_simplex_lp`** — Tableau Simplex LP solver (`8` constraints, `8` decision variables,
   `9 x 17` IEEE-754 `f64` tableau, Bland's rule pivot selection, exact `1000x` scaled objective
   checksum).

## 2. Bit-Exact Parity & Runtime Verification

Verified zero-diff `stdout` parity (`diff -u` exit `0`) across C11 (`-O3 -march=native`), stripped
Zed AOT ELF (`zedc build --strip --dot-assign`), and Zed JIT (`zedc run --dot-assign`) with
`ZED_RT_ASSERT_UNIQUE=1` (`live_objects() == 0` at exit):

| Mode | Workload | `n` | `solved` | `ops` | 56-bit Checksum (`hash`) |
| --- | --- | ---: | ---: | ---: | ---: |
| `--test` | `w1_cdcl_sat` | 64 | 43 | 797 | `54966904888464674` |
| `--test` | `w2_nqueens` | 2 | 5,360 | 333,852 | `262074797` |
| `--test` | `w3_dlx_sudoku` | 4 | 4 | 7,219 | `71573981051937706` |
| `--test` | `w4_simplex_lp` | 32 | 32 | 158 | `7114248956188914` |
| `all` | `w1_cdcl_sat` | 2,048 | 1,362 | 24,355 | `66460903007248192` |
| `all` | `w2_nqueens` | 64 | 171,520 | 10,683,264 | `26882522409591511` |
| `all` | `w3_dlx_sudoku` | 32 | 32 | 57,752 | `57161756448041079` |
| `all` | `w4_simplex_lp` | 1,024 | 1,024 | 5,895 | `5873782063158826` |

Static & binary audit gates:

- `zedc fmt --check zed`: `7/7` formatted, `0` failures.
- `zedc check --deny-warnings --dot-assign`: `0` errors / `0` warnings (`zed/main.zed`: `6`
  units; `zed/neg_controls.zed`: `2` units).
- Stripped AOT ELF audit: `solver_zed` = `605,576` bytes (`< 1 MB`), `neg_controls` = `257,216`
  bytes (`< 1 MB`), `0` compiler symbols (`nm`/`nm -D`), `0` RPATH/RUNPATH entries (`readelf -d`).
- Hygiene gate: `OVER_500 = 0`, `OVER_110 = 0`, `OVER_80_FN = 0`, `BANNED = 0`.

## 3. Core-0 Hardware-PMU Shootout (C11 `-O3 -march=native` vs Zed AOT)

Measured via `pmu_run --pin-core0` (`ZED_BENCH_REQUIRE_PMU=1`, `ZED_RT_ASSERT_UNIQUE=1` for
Zed, `PERF_COUNT_HW_INSTRUCTIONS` + `PERF_COUNT_HW_CPU_CYCLES`, 3-trial median):

| Workload | C11 Inst | Zed Inst | Inst Ratio | C11 Cycles | Zed Cycles | Cyc Ratio | Wall Ratio |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `w1` (CDCL SAT) | 23,723,251 | 789,047,882 | 33.26x | 11,265,715 | 211,960,632 | 18.81x | 12.25x |
| `w2` (N-Queens) | 373,896,362 | 6,300,530,069 | 16.85x | 224,751,239 | 1,300,706,596 | 5.79x | 6.06x |
| `w3` (DLX Sudoku) | 24,315,498 | 18,803,842,530 | 773.33x | 20,238,855 | 4,535,571,724 | 224.10x | 196.29x |
| `w4` (Simplex LP) | 3,839,594 | 151,695,632 | 39.51x | 2,874,878 | 30,883,792 | 10.74x | 4.75x |
| `all` | 425,426,101 | 26,044,684,955 | 61.22x | 255,036,740 | 6,097,893,183 | 23.91x | 20.67x |

## 4. `1x -> 8x` Asymptotic Scaling & Fail-Closed Negative Controls

All four Zed solver workloads scale linearly at `~8.0x` instructions with `O(1)` (`~1.00x`) peak
RSS, while both fail-closed negative controls trip their upper bounds:

| Benchmark | Scale | `1x` Inst | `8x` Inst | Inst Ratio | RSS (`1x->8x` KB) | Gate |
| --- | --- | ---: | ---: | ---: | --- | --- |
| `w1` | `256->2048` | 97,996,744 | 789,050,631 | **8.052x** | `532->552` (`1.04x`) | PASS |
| `w2` | `8->64` | 787,805,952 | 6,300,532,353 | **7.998x** | `532->536` (`1.01x`) | PASS |
| `w3` | `4->32` | 2,350,741,583 | 18,803,843,992 | **7.999x** | `1080->1072` (`0.99x`) | PASS |
| `w4` | `128->1024` | 19,341,025 | 151,698,332 | **7.843x** | `556->556` (`1.00x`) | PASS |
| `neg_quad` | `64->512` | 610,474 | 23,839,423 | **39.05x** | `O(N^2)` control | PASS (`>10.5x`) |
| `neg_alloc` | `128->1024` | 1,338,664 | 9,276,688 | `6.93x` | `316->776` (**2.46x**) | PASS (`>1.5x`) |

## 5. Remaining `zedc` Compiler-Pushdown Gaps Cataloged

Diagnostics from `zedc mem` and `zedc size zed/main.zed` (`text = 370,900 B`) identify five
concrete, high-leverage compiler-pushdown opportunities in `zedc`:

1. **Multi-Array Record Field Uniqueness & CoW Amplification (`w3_dlx_sudoku`: `773.33x` inst /
   `224.10x` cyc).**
   `zedc mem zed/w3_dlx_sudoku.zed` shows `reuse=0` across all 17 functions, while `cover`
   (`dup=6, drop=19, rest=5`, `16,192 B`), `uncover` (`dup=7, drop=21, rest=4`, `17,608 B`), and
   `dlx_search` (`dup=7, drop=30`, `21,072 B`) emit `dup` on `Dlx` record fields (`l`, `r`, `u`,
   `d`, `sz` of length `3,250`) prior to `list_set` updates. That transiently elevates array refcount
   above `1`, triggering `O(3,250)` CoW clones inside inner link-relinking loops.
   *Pushdown target:* interprocedural unique-field borrow/move propagation + in-place record
   dismantle/restitute without intermediate `dup` when the parent record is dead after update.
2. **Scalar Bitwise Recursion Boxing (`w2_nqueens`: `16.85x` inst / `5.79x` cyc).**
   `nq_dfs` has `rc=0` (zero heap objects), yet `zedc mem` reports `vals(unbox=39, rc=0, mix=28)`
   and `ops(drop=17)` with `4,456 B` of generated code (`__zed_u3_loc_nq_dfs`). Keeping loop-carried
   bitmasks and recursive return values as tagged `mixed` `ZedVal`s emits redundant tag checks and
   no-op `drop` guards on every node of the `166,926`-node search tree.
   *Pushdown target:* full scalar unboxing across `loop` `Theta` carriers and self-recursive `int`
   calls, eliminating `mixed` representations and dead `drop` calls when `rc=0`.
3. **Dense `f64` Tableau Unboxed Indexing & Inner-Loop Vectorization (`w4_simplex_lp`: `39.51x`
   inst / `10.74x` cyc).**
   `pivot` compiles to `21,552 B` (`vals(unbox=285, rc=33, mix=35)`, `ops(drop=21, rest=12)`).
   Each `tab[idx]` read/write in the row-elimination loop pays tagged-value unboxing, bounds checks,
   and per-iteration `list_set` dispatch rather than contiguous raw `f64*` loads/stores with
   FMA/SIMD vectorization.
   *Pushdown target:* specialized unboxed `[float]` contiguous backing + loop-bounds hoisting and
   SIMD/FMA lowering for affine `tab[r * cols + c]` loops.
4. **Code-Size & `mixed`-Value Bloat in Multi-Array State Loops (`w1_cdcl_sat`: `33.26x` inst /
   `18.81x` cyc).**
   `solve_instance__spec_2` (`45,728 B`, `mix=150`, `dup=10`, `drop=76`) and `propagate`
   (`22,184 B`, `mix=89`, `dup=1`, `drop=38`) carry `6` small `[int]` arrays (`len <= 192`) in
   loop state; keeping them `mixed` with `dup=10` causes both I-cache pressure and unnecessary
   clone checks during unit propagation and backjumping.
   *Pushdown target:* fixed-cap / small-array SROA + scalarized loop-state carriers to collapse
   function footprint and eliminate per-iteration RC traffic.
5. **CLI Tooling Gap — `zedc check-exe` Multi-Unit Manifest Resolution.**
   `zedc check-exe --dot-assign <bin> zed/main.zed` fails with `E_RES_UNKNOWN_UNIT` because
   `check-exe` parses `<SOURCE_OR_ZIR>` as a single file rather than consulting `zed.manifest`
   (unlike `zedc check` and `zedc build`). Auditing via `stat`, `readelf -d`, and `nm` confirms
   `solver_zed` (`605,576 B`) and `neg_controls` (`257,216 B`) meet every `< 1 MB`, `0` compiler
   symbol, and `0` RPATH invariant.
