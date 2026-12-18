# Hurwitz Algebras + Built-In AD Shootout (`DOCS/TODO §9.5`)

![Hurwitz Algebras + Built-In AD Shootout](hurwitz_ad_shootout.svg)

Apples-to-apples Core-0 Hardware-PMU (`perf_event_open`, `ZED_BENCH_REQUIRE_PMU=1`) shootout comparing
pure-Zed native Hurwitz algebras (`complex`, `quat4`, `oct8`, `alg_mul`, `alg_sub`, `conj`, `re`, `im`)
and built-in automatic differentiation (`jvp`, `vjp`, `grad`, `hvp`) against idiomatic C11
(`gcc -O3 -march=native -std=c11 -Wall -Wextra -Werror -lm`) with hand-derived Cayley-Dickson
algebras and analytic derivatives.

## Workloads & Exact Numerical Parity

Both implementations compute identical quantized (`1e6`) digests and 56-bit mixing checksums verified
with `diff -u` (exit code `0`) on both `--test` and `all` under `ZED_RT_ASSERT_UNIQUE=1`:

| ID | Hurwitz Algebra | Built-In AD | Default `N` | Exact Parity Digest (`diff -u` = 0) |
| :--- | :--- | :--- | ---: | :--- |
| `w1` | `complex` | Forward `jvp` | 200k | `chk=0a2a62f5f8967f` (`zr_u6=99930`, `zi_u6=131822`) |
| `w2` | `quat4` | Reverse `vjp` | 20k | `chk=0293f888b3fd9d` (`qw_u6=507264`, `qx_u6=268889`) |
| `w3` | `oct8` | Reverse `grad` | 8k | `chk=006eedb38d754a` (`e0_u6=-167744`, `e7_u6=-396717`) |
| `w4` | 4D $S^3$ potential | `hvp` + `grad` | 100k | `chk=1880275e69e535` (`w_u6=558719`, `z_u6=687768`) |

## Core-0 Hardware-PMU Results (Pure Zed vs C11 `-O3 -march=native`)

All runs pinned to CPU Core 0 (`sched_setaffinity`) with `ZED_BENCH_REQUIRE_PMU=1` and
`ZED_RT_ASSERT_UNIQUE=1` (verifying `0 B` inner heap leaks):

| Workload | Lang | Instructions | Cycles | IPC | Wall (ms) | Peak RSS (KB) | Zed / C11 Cycles |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| `w1` (`N=200k`) | C11 | 10,342,838 | 11,112,215 | 0.93 | 62.98 | 0 | 1.00x |
| `w1` (`N=200k`) | Zed | 24,704,103 | 13,673,578 | 1.81 | 11.55 | 540 | **1.23x** |
| `w4` (`N=100k`) | C11 | 20,942,872 | 16,403,120 | 1.28 | 6.48 | 0 | 1.00x |
| `w4` (`N=100k`) | Zed | 317,835,122 | 76,985,219 | 4.13 | 28.25 | 552 | **4.69x** |
| `w2` (`N=20k`) | C11 | 5,882,865 | 4,684,899 | 1.26 | 5.66 | 0 | 1.00x |
| `w2` (`N=20k`) | Zed | 6,697,918,650 | 1,729,095,714 | 3.87 | 1,304.05 | 824 | 369.08x |
| `w3` (`N=8k`) | C11 | 8,647,097 | 3,809,899 | 2.27 | 4.47 | 0 | 1.00x |
| `w3` (`N=8k`) | Zed | 29,258,308,311 | 7,715,858,150 | 3.79 | 4,350.35 | 952 | 2,025.21x |

### Compiler Engineering Findings

1. **Near-C native `complex` + `jvp` (`1.23x` C cycles)**: Forward-mode `jvp` through native `ComplexF64`
   scalarizes cleanly into tight floating-point registers (`68` cycles/step vs `56` cycles/step in C11).
2. **Fast second-order `hvp` + `grad` (`4.69x` C cycles)**: Built-in Hessian-vector products plus reverse
   gradients execute at `4.13` IPC (`770` cycles/step) with zero hand-derived second derivatives.
3. **Actionable ZedC AD optimization target (`w2`/`w3`)**: Reverse-mode `vjp`/`grad` through nested
   Cayley-Dickson struct constructors (`OctF64 -> QuatF64 -> ComplexF64`) currently expands adjoint
   expressions without algebraic CSE/scalarization, yielding `~335k` instructions/step for `quat4`
   (`w2`) and `~3.66M` instructions/step for `oct8` (`w3`) despite `0 B` inner heap growth and exact
   linear `8.00x` scaling. Adding scalarized adjoint CSE for `QuatF64`/`OctF64` in ZedC's reverse-AD
   lowering will collapse this gap toward `w1`/`w4` levels.

## Core-0 PMU `1x -> 8x` Scaling & Fail-Closed Negative Controls

| Workload / Control | `1x N -> 8x N` | `1x` Insn | `8x` Insn | Ratio | Gate | Status |
| :--- | :--- | ---: | ---: | ---: | :--- | :--- |
| `w1` (`complex` + `jvp`) | 50k -> 400k | 6,403,107 | 49,107,013 | **7.67x** | `<= 9.0x` | PASS |
| `w2` (`quat4` + `vjp`) | 5k -> 40k | 1,674,744,621 | 13,395,484,987 | **8.00x** | `<= 9.0x` | PASS |
| `w3` (`oct8` + `grad`) | 2k -> 16k | 7,315,703,319 | 58,521,098,936 | **8.00x** | `<= 9.0x` | PASS |
| `w4` (`hurwitz` + `hvp`) | 25k -> 200k | 79,710,845 | 635,338,174 | **7.97x** | `<= 9.0x` | PASS |
| `neg_controls quad` | 64 -> 512 | 367,416 | 9,554,753 | **26.01x** | `> 10.5x` | FAIL-CLOSED PASS |
| `neg_controls alloc` | 32 -> 256 | 463,142 | 2,334,991 | **5.04x** | `> 1.5x` | FAIL-CLOSED PASS |

## Stripped ELF Sizes & Memory Hygiene

- `hurwitz_ad_zed` (`zedc build --strip --dot-assign`): **847,120 bytes (827.3 KB)** (`< 1 MB` PASS)
- `neg_controls` (`zedc build --strip --dot-assign`): **255,080 bytes (249.1 KB)** (`< 1 MB` PASS)
- `chart_svg` (`zedc build --strip --dot-assign`): **239,120 bytes (233.5 KB)** (`< 1 MB` PASS)
- Inner-loop heap allocations: **0 B** (`ZED_RT_ASSERT_UNIQUE=1` passes on every run; `peak_rss_kb`
  stays flat `<= 952 KB` across `1x -> 8x` scaling).

## Reproducing

```bash
cd benchmarks/hurwitz_ad_shootout
make fmt-check check test bench scale neg
```
