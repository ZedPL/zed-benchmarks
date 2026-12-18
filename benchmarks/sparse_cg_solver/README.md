# `sparse_cg_solver` — 2D Poisson CSR SpMV + Conjugate Gradient Solver

Benchmark comparing an idiomatic pure-Zed 2D 5-point Dirichlet Poisson CSR matrix builder + SpMV + Conjugate Gradient solver (`zed/main.zed`) against an exact-algorithm-equivalent C11 `-O3 -march=native -lm` reference (`c/main.c`).

## Algorithm & Parity Contract
- **Matrix (`A`):** Symmetric positive definite 2D 5-point Poisson Laplacian on an `M x M` interior grid (`N = M * M` unknowns, `nnz = 5*N - 4*M`; at `M = 128`, `N = 16,384`, `nnz = 81,408`) stored in Compressed Sparse Row (`row_ptr`, `col_idx`, `values`) format.
- **RHS (`b`):** Deterministic vector synthesized from a shared 31-bit LCG (`seed = 20261218`) scaled to `[-1.0, 1.0]`.
- **Zero-Allocation-Per-Iteration CG (`RC == 1`):** Pre-allocates `x`, `r`, `p`, and `ap` once before the CG loop and threads them as unbundled `[f64]` SSA values through `csr_spmv_inplace`, `axpy_inplace`, fused `axpy_dot_inplace` (`r -= alpha * ap` + `dot(r, r)` in one pass), and `xpay_inplace`. Every `.set` uses `[]` on `#outOfBounds` (zero `RC == 2` receiver-capture fallbacks, zero per-iteration heap allocations).
- **Verification:** Solves to relative residual `||r||_2 / ||b||_2 <= 1e-12`, verifies the true residual `||b - A*x||_2 / ||b||_2` via a final SpMV (`res_ok=1`, `res_e12=0`), and emits `x_norm` plus a 32-bit FNV-1a digest over 16 strided solution entries.

## Core-0 Hardware-PMU Results (`M = 45, N = 2025` -> `M = 128, N = 16384`)

| Implementation | `M = 45` (`175` iters) Insns | `M = 128` (`497` iters) Insns | Per-Iter Scaling (`8.09x` N) | `M = 128` Cycles | `M = 128` IPC | Stripped ELF |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| C11 (`gcc -O3 -march=native -lm`) | `20,265,313` | `460,924,603` | `8.01x` (`O(N)`/iter; `22.74x` total `O(N^1.5)`) | `172,380,660` | `2.67` | `18.2 KB` |
| Zed AOT (`zedc`) | *Pending (`zedc` host)* | *Pending (`zedc` host)* | *Pending* | *Pending* | *Pending* | *Pending (`< 1 MB`)* |

### Verified Reference Outputs (C11 `-O3 -march=native`)
- `M = 16` (`N = 256`): `m=16 n=256 nnz=1216 iters=65 res_ok=1 res_e12=0 x_norm=7.998603 chk=83d446a7`
- `M = 45` (`N = 2025`): `m=45 n=2025 nnz=9945 iters=175 res_ok=1 res_e12=0 x_norm=113.698481 chk=01106233`
- `M = 64` (`N = 4096`): `m=64 n=4096 nnz=20224 iters=251 res_ok=1 res_e12=0 x_norm=176.846583 chk=30151849`
- `M = 128` (`N = 16384`): `m=128 n=16384 nnz=81408 iters=497 res_ok=1 res_e12=0 x_norm=327.454752 chk=2b882b70`

## Compiler & Codegen Findings
1. **SpMV Indirect Gather & Bounds-Check Elision:** The inner CSR loop `values[k] * x[col_idx[k]]` executes `~5` nonzeros per row (`40.46M` MACs at `M = 128`). Proving `k < nnz` and `col_idx[k] < n` statically (or via range types) eliminates 3 `#outOfBounds` checks per nonzero.
2. **Fused BLAS-1 Kernels:** Fusing `r -= alpha * ap` with `dot(r, r)` in `axpy_dot_inplace` halves memory traffic on `r` (`128 KB` at `N = 16,384`); further fusing `x += alpha * p` into the same loop (as in `c/main.c`) saves another pass over `p` once multi-array `RC == 1` loop mutation is lowered cleanly without register pressure.
3. **Unboxed `[f64]` & `[i32]` Backing Stores:** Lowering `[f64]` to contiguous unboxed `double*` and narrowing `col_idx` to 32-bit `i32` halves CSR index memory bandwidth (`325 KB` vs `651 KB` at `M = 128`), keeping the full working set inside L2/L3 cache.
