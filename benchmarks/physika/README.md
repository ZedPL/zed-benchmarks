# `physika` — Rigid-Body Physics Shootout (`voyager-so/physika` vs. Pure Zed)

Apples-to-apples benchmark, idiomatic pure-Zed port, multicore scaling analysis, and GPU
offload evaluation comparing upstream [`voyager-so/physika`](https://github.com/voyager-so/physika)
(patched Jolt Physics 5.7.0 + C++17 glue fracture) against a modular pure-Zed rigid-body
engine across all four standalone engine scenes: `pile`, `dominoes`, `rain`, and `glued`.

![Physika vs Pure-Zed Shootout](charts/physika_shootout.svg)

## Architecture

- **Reference Harness (`ref/`):**
  - `build_physika.sh` compiles upstream `voyager-so/physika` in both **stock** (shipped
    Linux x64 flags: SSE4.2, AVX/AVX2/FMA=OFF, GPU=OFF) and **native** (`-O3 -march=native`
    + AVX2/FMA) modes.
  - `pmu_run.c` wraps Linux `perf_event_open` (`PERF_COUNT_HW_INSTRUCTIONS`,
    `PERF_COUNT_HW_CPU_CYCLES`, `inherit=1`, `CLOCK_MONOTONIC_RAW`, `ru_maxrss`) with
    fail-closed `ZED_BENCH_REQUIRE_PMU=1` enforcement.
- **Idiomatic Pure-Zed Port (`zed/`):**
  - `state.zed`: End-to-end Structure-of-Arrays (SoA) flat unboxed `[f64]` / `[int]` buffers
    with Perceus `rc == 1` (`Unique`) in-place arena reuse (`0 B` per-step heap after warmup).
  - `math.zed`: Native Zed `int(x)` / `f64(n)` prelude casts (`floor_cell`, `int_to_f64`),
    fast near-unit Newton reciprocal square root (`fast_inv_sqrt_near1`), and LCG RNG.
  - `broadphase.zed`: `O(N)` spatial-hash grid with Fat-AABB / Verlet pair caching
    (`FAT_MARGIN = 0.035`, `MAX_BP_AGE = 8`), occupied cell-bound clamping, strictly
    descending bucket-chain early-exit, sleep culling, and intact-cluster elision.
  - `narrowphase.zed`: Inline AABB fast-reject, analytic sphere-sphere, sphere-box, inlined
    box-box SAT, floor plane, and continuous swept thin-plate anti-tunneling (`rain`: `0`
    tunneled, `79` recoveries).
  - `integrator.zed`: Symplectic linear and Hurwitz-quaternion rigid-body integrator
    (`integrate_linear` + `integrate_quats`), pre-gravity sleep detection, and `any_rot`
    quaternion-pass elision.
  - `solver.zed`: PGS/TGS-Soft contact solver with axis-aligned normal velocity fast paths,
    convergence early-exit (`PGS_CONV_EPS = 1.0e-4`), split Baumgarte position correction,
    and contact wake-up.
  - `glue.zed`: Zero-sag glued-cluster constraint solver and fracture detector
    (`pre_sag = 0.000000`, `broken = 188` vs Jolt's `206`), with Cauchy-Schwarz squared
    threshold `sqrt` guards and cluster detachment on fracture.
  - `parallel.zed`: Associative parallel fold (`>< (+)`) for thread-count-independent
    bit-identical trajectory checksums (`--single-core` == default multicore).
  - `gpu_kernel.zed`: Standalone GPU-offloadable SoA integration kernel targeting
    `--target gpu --gpu-backend spirv|cuda` with verified CPU-fallback parity (`0.051185`).
  - `chart_svg.zed`: Pure-Zed SVG chart generator (zero `.py` files committed).

## Hardware & Build Footprint

Measured on `Intel(R) Xeon(R) 6985P-C` (**2 online vCPUs**, AVX2/FMA, headless Linux VM with
no physical GPU / `glslc` / `nvcc`).

| Binary | Size | Peak RSS (`pile 512`) | Peak RSS (`glued 512`) |
| --- | ---: | ---: | ---: |
| `physika_engine_stock` (C++17 / Jolt) | 4.30 MB | 4.89 MB | 15.94 MB |
| `physika_engine_native` (`-march=native`) | 4.30 MB | 5.00 MB | 15.63 MB |
| `physika_zed` (Round 4 stripped AOT ELF) | **1.57 MB** | **2.32 MB** | **2.45 MB** |

## Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1`)

| Scene | Physika Native | Zed Round 2 | Zed Round 3 | **Zed Round 4** | Delta vs R3 | Gap vs Native |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `pile` (512, 40f) | 1.01B | 19.24B | 15.82B | **14.73B** | **-6.87%** | `14.65x` |
| `dominoes` (400, 60f) | 2.13B | 31.69B | 30.18B | **26.81B** | **-11.18%** | `12.60x` |
| `rain` (512, 60f) | 1.28B | 9.26B | 6.33B | **6.29B** | **-0.61%** | **`4.93x`** |
| `glued` (512, 48f) | 9.35B | 68.55B | 52.41B | **32.71B** | **-37.59%** | **`3.50x`** |
| **Total (all 4)** | **13.76B** | **128.74B** | **104.74B** | **80.51B** | **-23.14%** | **`5.85x`** |

> **Round 4 Closure Highlights:**
> Eliminating all 65 `RC=2` `.set` fallbacks (`else #outOfBounds -> arr` -> `else #outOfBounds -> []`)
> and splitting `solver.zed` into `integrator.zed` + `solver.zed` (achieving `OVER_500 = 0`,
> `OVER_110 = 0`, `OVER_80_FN = 0`, `RC2_SET = 0`) cut total Core-0 retired instructions by
> **-23.14%** vs Round 3 (`-37.59%` on `glued` alone, now **`3.50x`** vs C++ native with
> **6.24x lower RSS**) while keeping **100% bit-identical** checksums and physical invariants
> across all 4 scenes under `ZED_RT_ASSERT_UNIQUE=1`.

## Multicore Scaling (`1, 2, 4, 8` Threads on 2 vCPUs) & Invariants

- **Physika (`pile 512`):** Regresses **2.72x** from `1t -> 8t` (`173.7 ms -> 472.1 ms`,
  IPC drops `2.21 -> 0.73`) due to Jolt job barriers + narrowphase `std::mutex` contention.
- **Pure Zed Round 4 (`pile 512`):** Holds flat **~3.93 IPC** (`3.94 / 3.93 / 3.93 / 3.91`,
  `3.94` on `--single-core`) with **bit-identical checksum `1227704584`** across `1, 2, 4, 8`
  threads and `--single-core`.
- **`1x -> 8x` PMU Scaling (cap `< 10.5x`):** `rain` (`128 -> 1024`, 60f) **`9.15x`** PASS,
  `dominoes` (`100 -> 800`, 60f) **`8.30x`** PASS; fail-closed negative controls `neg_quad`
  (**`53.24x`**) and `neg_alloc` (**`48.18x`**) REJECTED.
- **Parity & Hygiene:** `JIT (ZED_RT_ASSERT_UNIQUE=1) == AOT ELF == AOT 1-core` exact match,
  `live_objects() == 0`, `gpu_cpu_fallback_parity = 0.051185206534367984`.

## Reproduction

```bash
cd benchmarks/physika/ref
make pmu_run zed ZEDC=/path/to/zedc
ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 /tmp/physika-bin/pmu_run --pin-core0 -- /tmp/physika-bin/physika_zed all
```
