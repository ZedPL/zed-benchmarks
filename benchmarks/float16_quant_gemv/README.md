# `float16_quant_gemv`

Deterministic 4-bit block-quantized matrix-vector multiply (`Q4` weights with IEEE-754 `f16` per-group scales) accumulating exact `f64` dot products.

## Workload

- Matrix dimensions: `M = N` rows by `K = 128` columns, partitioned into `4` groups of `GROUP_SIZE = 32` weights (`16` packed bytes per group, two signed 4-bit nibbles per byte in `[-8, 7]`).
- Per-group scale: deterministic IEEE-754 binary16 (`f16`) bit pattern decoded cleanly into `f64` (`sign`, 5-bit exponent with bias 15, 10-bit significand; handles normal and subnormal values without hardware `f16` intrinsics).
- Input vector `x[0..<128]`: deterministic `f64` vector initialized from the same 31-bit LCG.
- Accumulation: exact IEEE-754 `f64` multiply-add (`-ffp-contract=off` in C11 to disable FMA contraction and guarantee cross-toolchain bit-exact parity). Each row dot product is quantized to fixed-point `round(dot * 1024)` (half-away-from-zero), summed into `sum_q1024`, and folded into a 32-bit FNV-1a digest.

## Build & Run

```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o float16_quant_gemv_c
./float16_quant_gemv_c 4096

# Pure Zed (stripped AOT)
zedc build --strip --opt release --dot-assign zed/main.zed -o float16_quant_gemv_zed
./float16_quant_gemv_zed 4096

# 4-way Zed parity (interp == opt-off == opt-release == AOT)
zedc run --diff-interp --dot-assign zed/main.zed -- 4096

# Hardware-PMU 1x -> 8x linear scaling gate
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 512 --runs 5 zed/main.zed
```

## Canonical Output Parity

| `N` | Expected Output (`C == AOT == opt-release == opt-off == interp`) |
| ---: | :--- |
| `64` | `rows=64 cols=128 groups=4 sum_q1024=-2840066 chk=53930999` |
| `512` | `rows=512 cols=128 groups=4 sum_q1024=-28325985 chk=fda1dce4` |
| `4096` | `rows=4096 cols=128 groups=4 sum_q1024=-242015803 chk=a68587d2` |
