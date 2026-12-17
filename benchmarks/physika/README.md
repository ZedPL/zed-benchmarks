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
    (`FAT_MARGIN = 0.035`, `MAX_BP_AGE = 8`), exact AABB cell-range probing, empty-bucket
    fast-skip, sleep culling, and intact-cluster elision.
  - `narrowphase.zed`: Inline AABB fast-reject, analytic sphere-sphere, sphere-box, box-box
    SAT, floor plane, and continuous swept thin-plate anti-tunneling (`rain`: `0` tunneled,
    `79` recoveries).
  - `solver.zed`: Symplectic Hurwitz-quaternion integrator (`integrate_linear` +
    `integrate_quats`), pre-gravity sleep detection, PGS/TGS-Soft contact solver with
    convergence early-exit (`PGS_CONV_EPS = 1.0e-4`), split Baumgarte position pass, and
    contact wake-up.
  - `glue.zed`: Zero-sag glued-cluster constraint solver and fracture detector
    (`pre_sag = 0.000000`, `broken = 188` vs Jolt's `206`), with Cauchy-Schwarz squared
    threshold `sqrt` guards and cluster detachment on fracture.
  - `parallel.zed`: Associative parallel fold (`>< (+)`) for thread-count-independent
    bit-identical trajectory checksums (`--single-core` == default multicore).
  - `gpu_kernel.zed`: Standalone GPU-offloadable SoA integration kernel targeting
    `--target gpu --gpu-backend spirv|cuda` with verified CPU-fallback parity (`0.051185`).
  - `chart_svg.zed`: Pure-Zed SVG chart generator (zero `.py` files committed).

## Hardware & Build Footprint

Measured on `Intel(R) Xeon(R) Platinum 8481C` (Sapphire Rapids, **2 online vCPUs**, AVX2/FMA,
headless VM with no physical GPU / `glslc` / `nvcc`).

| Binary | Size | Peak RSS (`pile 512`) | Peak RSS (`glued 512`) |
| --- | ---: | ---: | ---: |
| `physika_engine_stock` (C++17 / Jolt) | 4.30 MB | 4.89 MB | 15.94 MB |
| `physika_engine_native` (`-march=native`) | 4.30 MB | 5.00 MB | 15.63 MB |
| `physika_zed` (Round 2 stripped AOT ELF) | **931 KB** | **2.02 MB** | **2.45 MB** |

## Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1`)

| Scene | Physika Native | Zed Round 1 (v3) | Zed Round 2 | Delta vs v3 | Gap vs Native |
| --- | ---: | ---: | ---: | ---: | ---: |
| `pile` (512, 40f) | 1.01B (178 ms) | 48.03B | **19.24B** | **-59.95% (2.50x)** | `47.8x -> 19.1x` |
| `dominoes` (400, 60f) | 2.13B (377 ms) | 61.67B | **31.69B** | **-48.62% (1.95x)** | `29.0x -> 14.9x` |
| `rain` (512, 60f) | 1.28B (246 ms) | 29.98B | **9.26B** | **-69.11% (3.24x)** | `23.5x -> 7.25x` |
| `glued` (512, 48f) | 9.35B (1502 ms) | 328.90B | **68.55B** | **-79.16% (4.80x)** | `35.2x -> 7.33x` |
| **Total (all 4)** | **13.76B** | **468.59B** | **128.74B** | **-72.53% (3.64x)** | **`34.1x -> 9.36x`** |

> **Round 2 Highlights & Remaining Compiler Bottleneck:**
> Across all 4 scenes, Round 2 cuts total Core-0 retired instructions by **-72.53% (3.64x)**
> while improving `glued` fracture fidelity (`broken = 188` vs Jolt's `206`, `pre_sag = 0.000000`)
> and preserving `0` tunneled rain droplets (`recoveries = 79`, `min_z = 1.015000`). Disassembly
> confirms the remaining `7.25x–19.1x` gap vs C++17/Jolt is dominated by `zedc` lowering `[f64]`
> array loads as `ValRepr::BoxedWord` (~30 x86-64 instructions per scalar `f64` op for tag
> unmasking, NaN canonicalization, and re-tagging) and software prelude `sqrt(x)` instead of
> hardware `vsqrtsd`.

## Multicore Scaling (`1, 2, 4, 8` Threads on 2 vCPUs) & Invariants

- **Physika (`pile 512`):** Regresses **2.72x** from `1t -> 8t` (`173.7 ms -> 472.1 ms`,
  IPC drops `2.21 -> 0.73`) due to Jolt job barriers + narrowphase `std::mutex` contention.
- **Pure Zed Round 2 (`pile 512`):** Holds flat **~3.82 IPC** (`3.82 / 3.82 / 3.82 / 3.82`,
  `3.84` on `--single-core`) with **bit-identical checksum `1227704584`** across `1, 2, 4, 8`
  threads and `--single-core`.
- **`1x -> 8x` PMU Scaling (cap `<= 10.5x`):** `rain` `8.51x` PASS, `dominoes` `8.33x` PASS;
  fail-closed negative controls `neg_quad` (`56.96x`) and `neg_alloc` (`41.57x`) REJECTED.
- **4-Way & Leak Parity:** `JIT (ZED_RT_ASSERT_UNIQUE=1) == AOT ELF == AOT 1-core` across all
  4 scenes (`0` compiler symbols, `953,808 B` stripped ELF).

## Reproduction

```bash
cd benchmarks/physika/ref
make pmu_run zed ZEDC=/path/to/zedc
ZED_BENCH_REQUIRE_PMU=1 /tmp/physika-bin/pmu_run --pin-core0 -- /tmp/physika-bin/physika_zed all
```
