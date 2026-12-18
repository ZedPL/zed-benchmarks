# `fft_radix2` — Iterative In-Place Radix-2 Cooley-Tukey Complex FFT

Benchmark comparing an idiomatic pure-Zed iterative in-place Radix-2 Cooley-Tukey Complex FFT & IFFT (`zed/main.zed`) over split real/imag `[f64]` arrays against an exact-algorithm-equivalent C11 `-O3 -march=native -lm` reference (`c/main.c`).

## Algorithm & Parity Contract
- **Signal:** Deterministic `N`-point complex signal (`N` power of 2 in `16..=65536`, default `65536`) synthesized from a shared 31-bit LCG (`seed = 20261218`) scaled to `[-1.0, 1.0]`.
- **Precomputed Twiddles:** `N / 2` complex roots of unity `W_N^k = cos(-2*pi*k/N) + i*sin(-2*pi*k/N)` built once and reused for both forward FFT and conjugate inverse IFFT. Pure Zed computes twiddles via octant-reduced degree-13/14 Horner polynomials (`max_err = 2.046e-14` vs `libm` across all `32,768` angles at `N = 65536`).
- **In-Place Perceus `RC == 1` Execution:** Both `bit_reverse_permute` and `butterfly_block` thread split `re: [f64]` and `im: [f64]` independently through `set_f(xs, idx, v)` with `[]` out-of-bounds fallback (zero `RC == 2` receiver-capture fallbacks, zero intermediate array allocations inside the `log2(N)` butterfly stages).
- **Verification:** Checks Parseval energy conservation (`|E_time - E_freq| / E_time <= 1e-12`), FFT -> IFFT round-trip error (`max_k |x_inv[k] - x0[k]| <= 1e-12`), and a 32-bit FNV-1a digest over 16 strided spectral bins.

## Core-0 Hardware-PMU Results (`1x = 8192` -> `8x = 65536`)

| Implementation | `N = 8192` Insns | `N = 65536` Insns | `1x -> 8x` Ratio | `N = 65536` Cycles | `N = 65536` IPC | Stripped ELF |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| C11 (`gcc -O3 -march=native -lm`) | `4,254,348` | `37,832,550` | `8.89x` (`O(N log N)` PASS) | `17,637,200` | `2.15` | `14.2 KB` |
| Zed AOT (`zedc`) | *Pending (`zedc` host)* | *Pending (`zedc` host)* | *Pending* | *Pending* | *Pending* | *Pending (`< 1 MB`)* |

### Verified Reference Outputs (C11 `-O3 -march=native`)
- `N = 16`: `n=16 energy=9.921561 parseval_ok=1 roundtrip_ok=1 max_err_e12=0 chk=227dba22`
- `N = 1024`: `n=1024 energy=672.007594 parseval_ok=1 roundtrip_ok=1 max_err_e12=0 chk=14becd5c`
- `N = 8192`: `n=8192 energy=5518.827199 parseval_ok=1 roundtrip_ok=1 max_err_e12=0 chk=ff9c0a8c`
- `N = 65536`: `n=65536 energy=43855.710998 parseval_ok=1 roundtrip_ok=1 max_err_e12=0 chk=b3aac167`

## SIMD & Codegen Findings
1. **Split Real/Imag Layout Enables Contiguous SIMD:** Storing `re` and `im` as separate `[f64]` arrays lets LLVM vectorize stages with `half >= 4` (`AVX2` 4-wide `f64` FMA) without complex deinterleaving shuffles (`vperm2f128`/`vunpcklpd`), provided `zedc` lowers `[f64]` to unboxed contiguous `double*` storage and proves `u < n`, `v < n`, `idx < n/2` to elide `#outOfBounds` checks inside `butterfly_block`.
2. **Stage-0/1 Specialization:** Stages `half = 1` (`wr = 1, wi = 0`) and `half = 2` (`(1, 0)` and `(0, +-1)`) can skip twiddle loads and complex multiplies; specializing those first two stages removes `2 / 16` (`12.5%`) of butterfly work at `N = 65536`.
3. **RC == 1 Aliasing Discipline:** Keeping `re` and `im` as unbundled SSA parameters (never inside a mutable record) and returning `[]` on `#outOfBounds` guarantees Perceus sees `RC == 1` at every `set_f` call (`ZED_RT_ASSERT_UNIQUE=1`).
