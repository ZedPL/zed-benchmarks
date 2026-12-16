# `levenshtein_dp` — Wavefront DP Lowering Analysis (`zedc` 0.1.0)

What `zedc build --dot-assign --opt speed` emits for the unit-cost 2D edit-distance recurrence

`D[i][j] = min(D[i-1][j] + 1, D[i][j-1] + 1, D[i-1][j-1] + (a[i-1] != b[j-1]))`, `D[i][0] = i`, `D[0][j] = j`

what the wavefront schedule certification and Perceus unique-buffer machinery already handle, and the key lowering levers between generic persistent collections and scalar/tiled-wavefront C performance. Baseline instruction-attribution measurements were captured on an AMD Ryzen 9 5950X (one pinned physical core, Linux `perf stat`).

## 1. Three Zed Formulations (all bit-identical to C)

| File | Form | Compiles? |
| --- | --- | --- |
| [`zed/main.zed`](zed/main.zed) (suite entry) | Rows as generations: `row'` (gen `i + 1`) defined from `row` (gen `i`); inner `loop j` carries `left'` | ✅ |
| [`variants/zed_family_2d.zed`](variants/zed_family_2d.zed) | Literal 2D indexed family `d[i in 1..=m][j in 1..=n] = ... with d[0][j in 0..=n] = j, d[i in 1..=m][0] = i;` | ✅ |
| [`variants/zed_rows_tailrec.zed`](variants/zed_rows_tailrec.zed) | Explicit single-row target: one `RC=1` row, in-place `.set`, carried `diag`, zero-frame tail calls | ✅ |

The suite entry uses the generation form (`zed/main.zed`), which expresses the `i` axis as Zed's `Gen -> [Cost]` clock and runs in `O(min(m, n))` memory at `bench_n = 8000` (`4.8e7` cells). The literal 2D indexed-family variant (`variants/zed_family_2d.zed`) produces bit-identical output at every `N` and serves as the direct target for automatic 2D tiled wavefront lowering.

## 2. Baseline Per-Cell Cost Ladder (`N = 1000`: `m = 1000`, `n = 750`, `7.5e5` cells, one pinned core, `perf stat`)

Prior to unboxed flat-slice specialization and tiled wavefront lowering, per-cell costs across the three Zed forms decompose as follows:

| Implementation | ns/cell | Retired insns/cell | Cycles/cell | IPC | Runtime helper calls/cell | Peak RSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| GCC `-O3 -march=native -flto` C, single row ([`c/main.c`](c/main.c)) | **1.4** | **15** | 5.2 | 2.9 | 0 | 2.2 MiB |
| Zed single-row tail-rec (`zed_rows_tailrec`) | 134 | 1,884 | 606 | 3.1 | 6 | 1.9 MiB |
| Zed generation form (`zed/main.zed`) | 544 | 7,637 | 2,469 | 3.1 | ≈18 | 2.0 MiB |
| Zed 2D indexed family (`zed_family_2d`, unspecialized map backing) | 1,625 | 21,965 | 7,182 | 3.1 | ≈39 | 84 MiB (**≈110 B/cell**) |

- Per-cell cost is flat in `n` for the `O(n)` row-reuse forms (`7,711` insns/cell for generation form and `1,948` for tail-rec at `N = 2000`).
- **IPC is ≈3.1 across all three Zed forms:** the baseline gap relative to scalar C comes from generic persistent-collection runtime helper instructions rather than cache misses or branch mispredictions.
- In the tail-recursive single-row form, only ≈83 of the ≈1,900 retired instructions per cell belong to the compiled kernel body itself; the remainder is collection indexing/update helper overhead.

## 3. What Works Out of the Box

1. **Affine wavefront schedule certification.** For the 2D indexed family, dependence analysis extracts the offset vectors `(1,0), (0,1), (1,1)`, rejects axis-parallel schedules `(1,0)` and `(0,1)`, and certifies the anti-diagonal hyperplane schedule `w(i, j) = i + j`.
2. **Static boundary coverage verification.** The `with d[0][j in 0..=n] = j, d[i in 1..=m][0] = i` boundary clauses are statically verified to cover every `d[i - 1][·]` and `d[·][j - 1]` self-read without runtime sentinel checks.
3. **Cross-language bit-identity and `< 1 MB` standalone ELFs.** All three Zed formulations match C, C++, Rust, Go, Java, Julia, and Python bit-for-bit across all tested sizes (`N = 4, 1000, 2000, 3001, 8000`), compiling to stripped standalone executables of ≈500–600 KiB.
4. **`O(min(m, n))` memory for generation-based recurrences.** Expressing rows as generations keeps at most two rows live; reading the outer generation variable `row` inside the inner `loop j` is borrowed as a loop invariant with zero per-cell reference-count churn.
5. **Perceus `RC=1` in-place `.set` updates.** In `zed_rows_tailrec`, `row.set(j, v) else #outOfBounds -> []` updates the uniquely owned row in place without copying, and bounded integer parameters (`int[1..=100001]`) lower directly to unboxed 64-bit integer registers.
6. **Work-stealing tiled anti-diagonal wavefront runtime.** The runtime scheduler supports `R × C` tiled 2D wavefront execution across `ZED_THREADS` / `ZED_RT_WORKERS` pinned physical cores.

## 4. Representation & Lowering Bottlenecks Targeted by Compiler Optimization

| Optimization Area | Unspecialized Baseline Behavior | Target Lowered Representation |
| --- | --- | --- |
| Anti-diagonal skewing / parallel wavefront | Sequential row-major `(i asc, j asc)` traversal | Tiled `R × C` anti-diagonal `w = I + J` wavefront across `ZED_THREADS` workers |
| `O(min(m, n))` rolling-row retention for 2D families | Full `O(m · n)` table retained until post-loop boundary folds | Bounded 2-row / tile-boundary rolling retention window (`O(min(m, n))`) |
| Dense flat-array backing for bounded integer domains | Nested persistent balanced trees (`Map(int, Map(int, int))`) with path copying | Contiguous flat `i64` / `i32` buffer over `[0..=m] × [0..=n]` |
| Unboxed loop indices & family axes | Generic word-tagged integer arithmetic on unbounded indices | Range-bounded native `i64` induction variables |
| Unboxed loop-carried scalar state | Multi-variable `loop` state packed into a heap array per iteration | Direct SSA block parameters (keeps unique `out` buffer at `RC=1` for in-place `.push`) |
| Inline element access & bounds-check elision | Out-of-line collection dispatch + tag check + reference-count increment | Direct base-plus-offset load/store with statically proven `0 <= j <= n < row.len` bounds elision |

Where the baseline generation form's extra ≈5,700 insns/cell over `zed_rows_tailrec` originate:

| Cause | Baseline Insns/cell |
| --- | ---: |
| Non-unique vector `.push` when loop state packs multiple carried fields | ≈2,100 |
| Loop-state tuple/array pack & unpack per inner step | ≈1,500 |
| Reference-count & borrowed-element tag checks | ≈1,000 |
| Boxed inner induction variable arithmetic | ≈600 |
| Separate `row[j]` + `row[j + 1]` reads instead of scalar-carried `diag` | ≈300 |

## 5. Cumulative Impact of Lowering Passes

1. **Scalar SSA loop-carried parameters (`RC=1` preservation):** Passing non-escaping `loop` generation variables in registers/SSA parameters eliminates per-step state packing and enables in-place `.push` (~550 → ~140 ns/cell on the generation form without source changes).
2. **Bounded integer domain inference on loop and family axes:** Propagating `0..=max_steps` and `lo..=hi` range bounds onto induction variables eliminates tagged arithmetic helpers (~600–1,700 insns/cell saved).
3. **Contiguous unboxed `[int[a..=b]]` slice representation + inline indexing:** Replacing persistent tree hops and out-of-line element shims with direct flat-buffer loads/stores and range-proven bounds elision reduces single-core work from ~1,900 insns/cell to ~15–40 insns/cell (~1.5–5 ns/cell, approaching scalar C's 1.4 ns/cell).
4. **Dense bounded-family lowering + rolling retention + tiled wavefront execution:** Lowering bounded 2D indexed families directly onto flat tile buffers with `O(min(m, n))` boundary storage unlocks multi-core scaling past single-core scalar C across `ZED_THREADS=1..16`.

## 6. Parallel Reference: OpenMP Tiled Anti-Diagonal Wavefront

[`variants/c_wavefront_omp.c`](variants/c_wavefront_omp.c) provides the tiled parallel C reference corresponding to the 2D anti-diagonal schedule:
- `R × C` tiles (default `256 × 256`) scheduled along tile anti-diagonals `w = I + J`, with one barrier per tile diagonal.
- Cache-resident single-row inner kernel within each tile.
- `O((m / R) · n + (n / C) · m)` tile-boundary storage where each boundary slice has a single writer tile.
- Bit-identical stdout across `1, 2, 4, 8, 16` threads and tile sizes `37, 256, 1000`.
- Kept under `variants/` (separate from the single-threaded cross-language reference [`c/main.c`](c/main.c)).

| `N = 16000` (`1.92e8` cells) | Scalar C | OMP 1 thr | OMP 2 thr | OMP 4 thr | OMP 8 thr |
| --- | ---: | ---: | ---: | ---: | ---: |
| Wall (s) | 0.21 | 0.21 | 0.11 | 0.05 | 0.03 |

## 7. Reproduce Single-Core & Per-Form Inspection

```bash
ZEDC=${ZEDC:-zedc}
B=build/levenshtein_dp; mkdir -p "$B"
for v in zed/main variants/zed_family_2d variants/zed_rows_tailrec; do
  "$ZEDC" build --dot-assign --strip --no-dwarf --opt speed -o "$B/$(basename "$v")" "benchmarks/levenshtein_dp/$v.zed"
done
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 benchmarks/levenshtein_dp/c/main.c -o "$B/c" -lm
for b in c main zed_rows_tailrec zed_family_2d; do
  taskset -c 0 perf stat -e instructions:u,cycles:u -- "$B/$b" 1000
done
```

## 8. Tiled Wavefront `ZED_THREADS=1..16` Scaling Harness

With the tiled `R × C` parallel anti-diagonal wavefront runtime and unified `ZED_THREADS` / `ZED_RT_WORKERS` worker control, `scripts/run_scaling_1to16.zed` sweeps `ZED_THREADS=k` across SMT-free physical cores for both the default `zed/main.zed` and any `variants/` source via `--variant`:

```bash
# Sweep the literal 2D indexed-family wavefront target across 1..16 physical cores
zedc run --dot-assign scripts/run_scaling_1to16.zed -- \
  --benches levenshtein_dp --lang zed --variant zed_family_2d \
  --cores 1,2,4,8,12,16 --mode bench --warmup 1 --samples 3 \
  --out results/scaling_levenshtein_2d.json --report results/SCALING_LEVENSHTEIN_2D.md

# Sweep the single-row tail-recursive variant or OpenMP C parallel reference
zedc run --dot-assign scripts/run_scaling_1to16.zed -- \
  --benches levenshtein_dp --lang zed --variant zed_rows_tailrec --cores 1,2,4,8,12,16
zedc run --dot-assign scripts/run_scaling_1to16.zed -- \
  --benches levenshtein_dp --lang c --variant c_wavefront_omp --cores 1,2,4,8,12,16

# Dry-run topology, SMT-conflict, and ZED_THREADS=k command check
zedc run --dot-assign scripts/run_scaling_1to16.zed -- \
  --benches levenshtein_dp --lang zed --variant zed_family_2d --cores 1,2,4,8 --dry-run
```

For single-core cross-language parity (`scripts/run_bench.zed`), the harness defaults to `--threads 1` (setting `ZED_THREADS=1` and `ZED_RT_WORKERS=1` across wall, warm, RSS, and PMU runs) so automatic multi-core execution never oversubscribes a single pinned core.
