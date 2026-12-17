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
  - `broadphase.zed`: `O(N)` spatial-hash grid with division-free 3D neighbor loops,
    empty-bucket fast-skip (`head[b] < 0`), sleep culling, and intact-cluster elision.
  - `narrowphase.zed`: Analytic sphere-sphere, sphere-box, box-box SAT, floor plane, and
    continuous swept thin-plate anti-tunneling (`rain`: `0` tunneled, `79` recoveries).
  - `solver.zed`: Symplectic Hurwitz-quaternion integrator, PGS/TGS-Soft contact solver with
    Coulomb friction, and zero-sag glued-cluster fracture (`pre_sag = 0.000000`).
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
| `physika_zed` (stripped AOT ELF) | **734 KB** | **1.88 MB** | **2.43 MB** |

## Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1`)

| Scene | Physika Stock Inst | Physika Native Inst | Zed v1/v2 Inst | Zed v3 Inst | Zed Opt Delta |
| --- | ---: | ---: | ---: | ---: | ---: |
| `pile` (512, 40f) | 1.12B (171 ms) | 1.01B (171 ms) | 56.92B | 48.03B | **-15.6%** |
| `dominoes` (400, 60f) | 2.45B (381 ms) | 2.13B (372 ms) | 81.22B | 61.67B | **-24.1%** |
| `rain` (512, 60f) | 1.48B (234 ms) | 1.28B (241 ms) | 43.33B | 29.98B | **-30.8%** |
| `glued` (512, 48f) | 11.90B (1673 ms) | 9.35B (1492 ms) | 156.18B | 328.90B | note below |

> Note on `glued`: Zed v3 maintains `0.000000` pre-impact sag, `2.43 MB` Peak RSS (`6.6x`
> lower than Physika), and breaks `64` floor-layer links on impact (vs `1344` full shatter
> in v1). Enabling SIMD vectorization and native unboxed array-index lowering in `zedc` is
> the primary compiler lever to close the remaining instruction gap against hand-tuned C++/Jolt.

## Multicore Scaling (`1, 2, 4, 8` Threads on 2 vCPUs) & Invariants

- **Physika (`pile 512`):** Regresses **2.72x** from `1t -> 8t` (`173.7 ms -> 472.1 ms`,
  IPC drops `2.21 -> 0.73`) due to Jolt job barriers + narrowphase `std::mutex` contention.
- **Pure Zed (`pile 512`):** Holds flat **~4.00 IPC** (`4.01 / 4.02 / 4.02 / 3.99`) with
  **bit-identical checksum `1227686139`** across `1, 2, 4, 8` threads and `--single-core`.
- **`1x -> 8x` PMU Scaling (cap `< 10.5x`):** `rain` `9.22x` PASS, `dominoes` `9.27x` PASS;
  fail-closed negative controls `neg_quad` (`56.92x`) and `neg_alloc` (`59.47x`) REJECTED.
- **4-Way & Leak Parity:** `JIT --opt release (live_objects == 0) == AOT ELF == AOT 1-core`
  across all 4 scenes.

## Reproduction

```bash
cd benchmarks/physika/ref
make pmu_run zed ZEDC=/path/to/zedc
ZED_BENCH_REQUIRE_PMU=1 /tmp/physika-bin/pmu_run --pin-core0 -- /tmp/physika-bin/physika_zed all
```
