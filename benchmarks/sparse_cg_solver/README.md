# `sparse_cg_solver` — 2D Poisson CSR SpMV + Conjugate Gradient Solver

Benchmark comparing an idiomatic pure-Zed 2D 5-point Dirichlet Poisson CSR matrix builder + SpMV + Conjugate Gradient solver (`zed/main.zed`) against an exact-algorithm-equivalent C11 `-O3 -march=native -lm` reference (`c/main.c`).

## Algorithm & Parity Contract
- **Matrix (`A`):** Symmetric positive definite 2D 5-point Poisson Laplacian on an `M x M` interior grid (`N = M * M` unknowns, `nnz = 5*N - 4*M`; at `M = 128`, `N = 16,384`, `nnz = 81,408`) stored in Compressed Sparse Row (`row_ptr`, `col_idx`, `values`) format.
- **RHS (`b`):** Deterministic vector synthesized from a shared 31-bit LCG (`seed = 20261218`) scaled to `[-1.0, 1.0]`.
- **Zero-Allocation-Per-Iteration CG (`RC == 1`):** Pre-allocates `x`, `r`, `p`, and `ap` once before the CG loop as unboxed `FlatF64` arrays (and `row_ptr`, `col_idx` as unboxed `FlatI64`) and threads them through single-loop tail-recursive kernels:
  - `csr_spmv_dot_tco`: fused CSR SpMV `ap = A * p` (`RC == 1` in-place `.set`) + `dot(p, ap)` in one pass, with 5-wide general CSR unrolling preserving exact left-to-right IEEE-754 rounding.
  - `cg_update_xr_tco`: 4x-unrolled fused `x += alpha * p`, `r -= alpha * ap`, and `rs_new = dot(r, r)` in one pass (`RC == 1`).
  - `xpay_tco`: 4x-unrolled `p = r + beta * p` in place (`RC == 1`).
  - Every `.set` uses `else #outOfBounds -> []` (zero `RC == 2` receiver-capture fallbacks, verified under `ZED_RT_ASSERT_UNIQUE=1` with zero per-iteration heap allocations).
- **Verification:** Solves to relative residual `||r||_2 / ||b||_2 <= 1e-12`, verifies the true residual `||b - A*x||_2 / ||b||_2` via a final SpMV (`res_ok=1`, `res_e12=0`), and emits `x_norm` plus a 32-bit FNV-1a digest over 16 strided solution entries.

## Core-0 Hardware-PMU Results (`M = 16 .. 128`, Median of 5 Runs)

Measured on Core 0 (`taskset -c 0`) via Linux `perf_event_open` (`PERF_COUNT_HW_INSTRUCTIONS`, `PERF_COUNT_HW_CPU_CYCLES`, `CLOCK_MONOTONIC`):

| Implementation | `M = 45` (`175` iters) Insns | `M = 128` (`497` iters) Insns | Per-Iter Scaling (`8.09x` N) | `M = 128` Cycles | `M = 128` IPC | Stripped ELF |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| C11 (`gcc -O3 -march=native -lm`) | `20,265,829` | `460,925,149` | `8.01x` (`O(N)`/iter; `22.74x` total) | `165,182,332` | `2.79` | `18.2 KB` (`18,608 B`) |
| Zed AOT Baseline (`origin/main` `63270b3`) | `356,932,721` | `8,191,723,415` | `8.08x` (`O(N)`/iter; `22.95x` total) | `1,219,580,438` | `6.72` | `371.0 KB` |
| Zed AOT Optimized (`zedc build --strip --dot-assign`) | `126,255,635` | `2,860,149,482` | `7.98x` (`O(N)`/iter; `22.65x` total) | `547,811,457` | `5.22` | `302.3 KB` (`309,536 B`) |

### `1x -> 8x` Scaling Breakdown (`M = 16, 45, 64, 128`)

| Grid (`M`, `N`, `nnz`, `iters`) | C11 Insns | C11 Cycles | Zed AOT Insns | Zed AOT Cycles | Zed / C11 Cycles |
| :--- | ---: | ---: | ---: | ---: | ---: |
| `M=16` (`N=256`, `nnz=1,216`, `65` iters) | `1,096,049` | `857,123` | `6,546,177` | `1,969,510` | `2.30x` |
| `M=45` (`N=2,025`, `nnz=9,945`, `175` iters) | `20,265,829` | `7,570,098` | `126,255,635` | `23,798,128` | `3.14x` |
| `M=64` (`N=4,096`, `nnz=20,224`, `251` iters) | `58,409,897` | `19,692,288` | `363,502,780` | `66,758,979` | `3.39x` |
| `M=128` (`N=16,384`, `nnz=81,408`, `497` iters) | `460,925,149` | `165,182,332` | `2,860,149,482` | `547,811,457` | `3.32x` |

### Pure-Zed Optimization Progression (`M = 128`, `N = 16,384`)
1. **Baseline (`origin/main` `63270b3`):** `8,191,723,415` insns, `1,219,580,438` cycles (`371 KB` stripped ELF). Unbounded `int` indices lowered to boxed BigInt runtime calls, and helper wrappers prevented flat fast-paths.
2. **Bounded Range Indices + Inline Indexing + Fused Kernels:** Bounding loop counters and CSR offsets (`int[0..=100000]`, `int[0..=16384]`, `int[2..=128]`), inlining `xs[i] else #outOfBounds -> ...`, and fusing `csr_spmv_dot` + `cg_update_xr` cut instructions **1.86x** (`8.19B -> 4.42B`) and cycles **1.75x** (`1.22B -> 696.6M`).
3. **Tail-Recursive 4x-Unrolled Kernels (`tail_calls=1..2`):** Replacing anonymous `loop { initial ... }` in hot kernels with tail-recursive functions eliminated the hidden boxed `int` loop counter (overflow + RC-drop checks per iteration), cutting instructions to `3.41B` and cycles to `597.8M`.
4. **Single-Loop Flat TCO `csr_spmv_dot_tco`:** Flattening the inner CSR row loop directly into `csr_spmv_dot_tco` with 5-wide general unrolling eliminated `8.14M` per-row helper calls and `24.4M` RC `inc`/`dec` ops, reaching **`2.86B` insns (`2.86x` total instruction reduction)** and **`547.8M` cycles (`2.23x` total cycle reduction)** at **`302.3 KB` stripped ELF**.

### Verified Bit-Identical Reference Outputs (C11 & Zed AOT with `ZED_RT_ASSERT_UNIQUE=1`)
- `M = 16` (`N = 256`): `m=16 n=256 nnz=1216 iters=65 res_ok=1 res_e12=0 x_norm=7.998603 chk=83d446a7`
- `M = 45` (`N = 2025`): `m=45 n=2025 nnz=9945 iters=175 res_ok=1 res_e12=0 x_norm=113.698481 chk=01106233`
- `M = 64` (`N = 4096`): `m=64 n=4096 nnz=20224 iters=251 res_ok=1 res_e12=0 x_norm=176.846583 chk=30151849`
- `M = 128` (`N = 16384`): `m=128 n=16384 nnz=81408 iters=497 res_ok=1 res_e12=0 x_norm=327.454752 chk=2b882b70`

## Compiler & Codegen Findings (`zedc inspect --emit clif`)
1. **Unused Hidden Boxed Counter in `loop { initial ... }`:** Even when an explicit bounded counter `k: int[0..=100000]` is threaded in `loop`, `zedc` lowers an unused hidden boxed `int` iteration counter with overflow and RC-drop checks on every iteration. Tail-recursive functions (`tail_calls=1..2`) compile to tight self-loops over raw `i64` registers without that overhead (`-23%` instructions).
2. **Remaining `3.32x` Cycle / `6.21x` Instruction Gap vs C11 `-O3 -march=native`:**
   - **Per-access bounds & tag checks (`bounds_elided=0`):** Every `FlatF64`/`FlatI64` load/store in `csr_spmv_dot_tco`, `cg_update_xr_tco`, and `xpay_tco` emits an array-tag check (`tag == 20/21`) and unsigned bounds check (`icmp ult idx, len`). Hoisting invariant array tag/length/data-pointer loads out of TCO self-loops and eliding proven in-bounds checks (`i + 4 <= n`) would remove the majority of remaining integer instructions.
   - **Per-store `RC == 1` & NaN canonicalization:** Each `.set` re-checks `RC == 1` and canonicalizes FP64 NaN (`fcmp uno` + `select`) per element, even across 4 consecutive unique `.set` stores to the same owned array.
   - **FP64 SIMD / FMA Auto-Vectorization:** GCC `-O3 -march=native` auto-vectorizes `cg_update_xr` and `xpay` into 256-bit AVX2 `vfmadd231pd` instructions (4 FP64 lanes/op), whereas the Cranelift AOT backend lowers scalar `fmul`/`fadd` (`--backend mlir-llvm` is unavailable on this host without `mlir-opt`).
