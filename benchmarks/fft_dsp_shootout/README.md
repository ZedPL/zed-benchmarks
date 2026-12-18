# Split-Radix FFT + 2D Heat Stencil Strict-IEEE Shootout (`fft_dsp_shootout`)

Apples-to-apples strict IEEE-754 shootout comparing idiomatic pure Zed (`--opt release --strip`,
`RC == 1` in-place `.set` and double-buffered grids) against C11 (`gcc -std=c11 -O3 -march=native
-ffp-contract=off`) on two numerical DSP/PDE kernels:

1. **Iterative Split-Radix DIF Complex FFT** (`N = 4096` -> `32768`, `1x -> 8x` scaling) using
   L-shaped Radix-2/Radix-4 butterflies and an identical degree-11/12 Taylor `sincos` polynomial.
2. **2D 5-Point Jacobi Heat Stencil** (`64x64 = 4096` -> `128x256 = 32768` cells, `40` steps,
   `1x -> 8x` scaling) using double-buffered `RC == 1` owned grids (`cur` / `nxt`).

![Split-Radix FFT and 2D Heat Stencil Core-0 PMU Shootout](fft_dsp_shootout.svg)

## Stripped AOT ELF & Strict-IEEE Parity
- **Stripped Zed AOT ELF (`zedc check-exe`)**: `379,168 bytes` (`< 1 MB`), `text=326,536`,
  `rodata=27,604`, `debug=0`, `compiler_symbols=0`, `rpaths=0`, `ZED_RT_ASSERT_UNIQUE=1` passed.
- **Bit-identical IEEE-754 Parity (`0 ULP` across Zed JIT, Zed AOT `--opt off`, Zed AOT
  `--opt release`, and C11 `-O3 -march=native -ffp-contract=off`)**:
  - `fft n=4096`: `fft_e=2721.344782`, `fft_chk=39aaddc5`
  - `fft n=32768`: `fft_e=22013.914322`, `fft_chk=8ba5e9ea`
  - `stencil n=4096`: `st_sum=24675.694960`, `st_chk=17713e85`
  - `stencil n=32768`: `st_sum=50925.801138`, `st_chk=88c00b05`

## Core-0 Hardware-PMU Results (5-Rep Median, `pmu_mode=hw`)

| Kernel & Scale | Zed (ms) | C11 (ms) | Zed Insns | C11 Insns | Zed Cyc | C11 Cyc | IPC |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| FFT `4096` (1x) | 21.152 | 4.528 | 29,733,198 | 1,455,629 | 12,898,780 | 926,928 | 2.31 |
| FFT `32768` (8x) | 119.422 | 13.450 | 257,250,019 | 12,302,773 | 103,039,960 | 7,649,346 | 2.50 |
| Stencil `4096` (1x) | 13.131 | 3.964 | 47,730,240 | 702,251 | 9,110,204 | 639,271 | 5.24 |
| Stencil `32768` (8x) | 79.939 | 7.616 | 387,550,503 | 4,391,275 | 67,388,102 | 2,456,908 | 5.75 |

- **`1x -> 8x` PMU Scaling**:
  - Zed Split-Radix FFT: `8.65x` retired instructions (`O(N log N)`, expected `8 * 15/12 = 10.0x`
    asymptotic upper bound; C11: `8.45x`).
  - Zed 2D Jacobi Stencil: `8.12x` retired instructions (`O(N)`, `<= 9.0x`; C11: `6.25x`).

## Compiler-Pushdown Gap Analysis
1. **2D affine bounds-check & `RC == 1` hoisting (88.3x insn gap on 2D stencil)**: The inner `c`
   loop accesses `row_u + c`, `row_d + c`, and `row + c ± 1` through `get_f`/`set_f`. Extending
   `#159` bounds-check elimination to 2D affine indices (`r * w + c`, `1 <= r < h - 1`,
   `1 <= c < w - 1`) and hoisting a single `RC == 1` uniqueness guard + raw `FlatF64` data pointer
   outside the inner loop will eliminate ~5 runtime checks per cell.
2. **256-bit SIMD lowering (`theta_vec_detect` -> `SimdKernelPlan`)**: `gcc -O3 -march=native`
   auto-vectorizes the inner `c` stencil loop across 4 `f64` lanes per AVX2 iteration. Wiring
   Zed's `theta_vec_detect` pass into Cranelift `SimdKernelPlan` (`Stencil1D3Pt` / 2D row
   vectorization) directly closes the remaining 4x throughput gap.
3. **In-register butterfly write-back on Split-Radix FFT (20.9x insn gap)**: Hoisting `FlatF64`
   base pointers for `(re, im, tw_c, tw_s)` across the inner `i0` butterfly loop and deferring
   NaN canonicalization to final butterfly write-back removes redundant tag/bounds traffic on
   each 4-point L-butterfly.

## Reproducing
```bash
zedc check --deny-warnings --dot-assign benchmarks/fft_dsp_shootout/zed/main.zed
zedc build --opt release --strip --output-mode silent benchmarks/fft_dsp_shootout/zed/main.zed -o /tmp/zed_fft
gcc -std=c11 -O3 -march=native -ffp-contract=off benchmarks/fft_dsp_shootout/c/main.c -o /tmp/c_fft -lm
gcc -std=c11 -O2 benchmarks/fft_dsp_shootout/pmu_run.c -o /tmp/pmu_run
/tmp/pmu_run 5 /tmp/zed_fft fft 32768
/tmp/pmu_run 5 /tmp/c_fft fft 32768
zedc run benchmarks/fft_dsp_shootout/chart_svg.zed > benchmarks/fft_dsp_shootout/fft_dsp_shootout.svg
```
