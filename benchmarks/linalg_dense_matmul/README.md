# `linalg_dense_matmul`

Deterministic square `N x N` dense `f64` matrix multiplication (`C = A * B`) benchmark comparing an idiomatic triple-loop modular C11 baseline (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`, no BLAS or AVX2 intrinsics) against pure Zed over flat `[f64]` arrays (`zedc build --dot-assign --strip --no-dwarf --opt speed`).

## Workload

- **CLI parameter `N`**: square matrix dimension `N x N` (clamped to `1..=1,024`).
  - `smoke_n = 16` (`4,096` multiply-adds)
  - `medium_n = 64` (`262,144` multiply-adds)
  - `bench_n = 256` (`16,777,216` multiply-adds)
- **Matrix construction & canonical digest**:
  - `A[i, k] = (((i * 7 + k * 13 + 3) mod 31) - 15) * 0.0625` (exact dyadic multiples of `1/16`).
  - `B[k, j] = (((k * 11 + j * 5 + 7) mod 29) - 14) * 0.0625` (exact dyadic multiples of `1/16`).
  - Every `C[i, j] = sum_k A[i, k] * B[k, j]` is exact in IEEE-754 binary64 (multiples of `2^-8`), ensuring bit-for-bit identical diagonal trace and weighted checksum across C and all Zed execution modes.
  - PMU `1x -> 8x` scaling (`bench_linalg_dense_matmul`) scales `rows x 64` by `64 x 64` (`16 -> 128` rows = `1x -> 8x` flops).
- **Output format**: `n=<N> trace=<%.6f> checksum=<%.6f>\n`
  - `smoke_n = 16`: `n=16 trace=-2.300781 checksum=19.656250` (`sha256: f258f6e1253708b4ee45ed1c68b8fc79c400e4b743046979fbf0b669b89835c2`)
  - `medium_n = 64`: `n=64 trace=2.808594 checksum=-44.554688` (`sha256: 520ccdc5b990ce24a47161ff76d847234cef362cd16f2f98feb8d91304869582`)
  - `bench_n = 256`: `n=256 trace=2.308594 checksum=-28.375000` (`sha256: cea6f2346c210705e67ec699638363c90a0065afccc006a29ef9248568f8ce3c`)

## Build & Run

```sh
# C baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -o matmul_c -lm
./matmul_c 256

# Zed AOT
zedc build --dot-assign --strip --no-dwarf --opt speed -o matmul_zed zed/main.zed
./matmul_zed 256

# Hardware-PMU 1x -> 8x scaling (rows 16 -> 128, inner K = 64)
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 16 zed/main.zed
```
