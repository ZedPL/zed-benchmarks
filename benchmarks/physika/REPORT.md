# Physika Rigid-Body Benchmark & Hygiene Closure Report (Round 4)

- **Repository**: `ZedPL/zed-benchmarks` (`benchmarks/physika/**` strictly disjoint scope)
- **Compiler**: `ZedPL/zedc` (`a1456e29d` via `/working_dir/.zed_shared_bin/zedc`)
- **C++ Reference**: `voyager-so/physika` (`-O3 -march=native` & stock)
- **Hardware**: `Intel(R) Xeon(R) 6985P-C`, 2 online vCPUs (`0, 1`), 7.8 GiB RAM, hardware PMU (`perf_event_open`), headless Linux VM (no physical GPU, no `/dev/dri`, no `glslc`/`nvcc`)
- **Runtime Gate**: `ZED_RT_ASSERT_UNIQUE=1` (`live_objects() == 0`) enforced on every single run

## 1. Core-0 Hardware PMU Results (`pmu_run --pin-core0`, `ZED_BENCH_REQUIRE_PMU=1`)

All Zed runs executed with `ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 ZED_RT_THREADS=1`. Hardware `RetiredInstructions` are deterministic across runs; wall time fluctuates with shared-VM load, so Core-0 PMU `RetiredInstructions` and `Cycles` are the authoritative performance metrics.

| Scene | C++ Native (`-O3 -march=native`) | Zed Round 2 | Zed Round 3 | **Zed Round 4 (Closure)** | Delta vs R3 | Ratio vs C++ Native |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| `pile` (512, 40f) | 1,005,487,603 | 19,235,694,427 | 15,818,568,287 | **14,731,165,720** | **-6.87%** | 14.65x |
| `dominoes` (400, 60f) | 2,127,668,309 | 31,686,914,682 | 30,182,863,191 | **26,808,904,427** | **-11.18%** | 12.60x |
| `rain` (512, 60f) | 1,276,685,675 | 9,262,168,224 | 6,331,012,598 | **6,292,505,591** | **-0.61%** | **4.93x** |
| `glued` (512, 48f) | 9,351,074,352 | 68,552,313,147 | 52,411,043,435 | **32,708,865,937** | **-37.59%** | **3.50x** |
| **Total (all 4)** | **13,760,915,939** | **128,737,090,480** | **104,743,487,511** | **80,505,066,144** | **-23.14% (-24.24B)** | **5.85x** |

### Physical Invariants & Memory Footprint (Zed Round 4)

| Scene | Contacts | Broken | Pre-Sag | Recoveries | Tunneled | Fallen | `min_z` | Checksum | Peak RSS (Zed vs C++ Native) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :--- | :--- |
| `pile` | 43,680 | 0 | `0.000000` | 0 | 0 | 497/512 | `0.050000` | `1227704584` (bit-identical) | 2.32 MB vs 4.89 MB (2.11x lower) |
| `dominoes` | 98,580 | 0 | `0.000000` | 0 | 0 | 340/400 | `0.100000` | `4697302250` (strict Coulomb) | 2.20 MB vs 4.88 MB (2.22x lower) |
| `rain` | 0 | 0 | `0.000000` | 79 | **0** | 0 | `1.015000` | `2864574714` (bit-identical) | 2.32 MB vs 4.78 MB (2.06x lower) |
| `glued` | 580,326 | 188 | **`0.000000`** | 0 | 0 | 0 | `0.050000` | `313673933` (bit-identical) | 2.45 MB vs 15.26 MB (**6.24x lower**) |

## 2. Round 4 Closure Changes (Hygiene + RC=1 Ownership Sweep)

1. **Zero `RC=2` `.set` Fallbacks (`65 -> 0`)**:
   - Replaced every `arr.set(i, v) else #outOfBounds -> arr` fallback across `state.zed`, `broadphase.zed`, `narrowphase.zed`, `integrator.zed`, `solver.zed`, and `glue.zed` with `else #outOfBounds -> []` (annotating `a1: [f64]` / `a1: [int]` in `fset2`/`iset2`).
   - Removing the live reference to `arr` inside the `else` branch eliminated redundant Perceus RC bumps and enabled true in-place `rc == 1` writes across the hot loops, cutting **`-24.24B` instructions (-23.14%)** vs Round 3 (`glued` dropped **`-37.59%`** from `52.41B` to **`32.71B`**, `3.50x` vs C++ native!) and shrinking stripped ELF size from `2.03 MB` to **`1.57 MB` (`1,651,032 B`)**.
2. **Modularization & Strict Hygiene Gates (`OVER_500 = 0`, `OVER_110 = 0`, `OVER_80_FN = 0`)**:
   - Split `solver.zed` (`532 LOC`) into `integrator.zed` (`265 LOC`) and `solver.zed` (`295 LOC`).
   - Refactored all 4 oversized functions (`broadphase_step`, `probe_body_aabb`, `narrowphase_step`, `integrate_linear`, `solve_contacts`) to strictly `<= 80` LOC via pure-scalar `BpBounds`/`CellBox` helpers, `with_broadphase_pairs`, `clear_contact_arena`, `domino_vx`, and `solve_pgs_sweep` with zero hot-loop overhead.
   - Fixed `ref/Makefile` (`zedc build --no-dwarf --opt release --deny-warnings --dot-assign` + post-link `strip`) so `make pmu_run zed` builds both `physika_zed` and `physika_zed_1c` cleanly.
   - Formatted all 12 `.zed` files with `zedc fmt`; verified `zedc fmt --check` and `zedc check --deny-warnings --dot-assign` on `main.zed`, `gpu_kernel.zed`, and `chart_svg.zed`.

## 3. Multicore Scaling (`1, 2, 4, 8` Threads) & Determinism

On `pile` (512 bodies, 400 substeps) under `ZED_RT_ASSERT_UNIQUE=1`, Pure-Zed maintains **100% bit-identical checksums (`1227704584`)** and ~3.93 IPC across `1, 2, 4, 8` threads and `--single-core` (whereas C++ Physika stock regresses `2.72x` in wall time from 1t to 8t on 2 vCPUs with IPC collapsing from `2.21` to `0.73`):

| Threads / Build | Instructions | Cycles | IPC | Peak RSS | Checksum |
| :---: | ---: | ---: | ---: | ---: | :--- |
| 1 | 14,731,167,717 | 3,737,422,162 | 3.9415 | 2,376 KB | `1227704584` |
| 2 | 14,731,167,035 | 3,750,709,409 | 3.9276 | 2,312 KB | `1227704584` |
| 4 | 14,731,167,705 | 3,749,514,734 | 3.9288 | 2,376 KB | `1227704584` |
| 8 | 14,731,168,018 | 3,771,658,380 | 3.9058 | 2,376 KB | `1227704584` |
| `--single-core` | 14,731,167,970 | 3,736,571,839 | 3.9424 | 2,376 KB | `1227704584` |

## 4. `1x -> 8x` Core-0 PMU Scaling & Fail-Closed Negative Controls

| Benchmark | 1x Insns | 8x Insns | Ratio | Gate (`< 10.5x`) | Status |
| :--- | ---: | ---: | ---: | :---: | :---: |
| `rain` (`128 -> 1024`, 60f) | 1,426,022,865 | 13,053,681,715 | **9.15x** | `< 10.5x` | **PASS** (`0` tunneled) |
| `dominoes` (`100 -> 800`, 60f) | 6,641,581,790 | 55,156,342,422 | **8.30x** | `<= 9.0x` | **PASS** (`84 -> 684` fallen) |
| `neg_quad` (`128 -> 1024`, negative control) | 1,655,435 | 88,142,924 | **53.24x** | `> 10.5x` | **REJECTED (fail-closed)** |
| `neg_alloc` (`128 -> 1024`, negative control) | 3,389,316 | 163,283,748 | **48.18x** | `> 10.5x` | **REJECTED (fail-closed)** |

## 5. GPU Offload & JIT-vs-AOT Parity

- **Host environment**: Headless Linux VM with **no physical GPU** (`/dev/dri`, `glslc`, and `nvcc` absent). Zero GPU hardware timings are fabricated.
- **GPU CPU-fallback parity**: `ZED_RT_ASSERT_UNIQUE=1 zedc run --dot-assign benchmarks/physika/zed/gpu_kernel.zed` -> **`0.051185206534367984`** (exact parity with `all` mode `0.051185`).
- **JIT vs AOT parity**: `zedc run --dot-assign benchmarks/physika/zed/main.zed -- pile 64 10` == `physika_zed pile 64 10` -> exact byte-for-byte match (`contacts=97 fallen=34 min_z=0.050000 checksum=9805554`).

## 6. Actionable Compiler & Port Recommendations to Beat C++ `physika` (`< 1.0x`)

Pure-Zed source optimization has now reduced total Core-0 instructions from `468.59B` (v3) -> `128.74B` (R2) -> `104.74B` (R3) -> **`80.51B` (R4, `5.85x` vs C++ native; `3.50x` on `glued`, `4.93x` on `rain`)**. Closing the final `3.5x–14.6x` gap to beat C++17/Jolt on equal cores requires four concrete compiler passes in `ZedPL/zedc` plus one port-level parallelization step:

1. **P0 — Per-Field Atom-Taint Precision in `RecordMake` (`crates/zed-codegen/src/proof_taint.rs` & `proof_opts.rs`)**:
   - Currently, any `atom_tainted` field entering `WorldState` taints the entire record, forcing `ValRepr::BoxedWord` on every `[f64]` load and ~28 x86-64 instructions per scalar `f64` arithmetic op (tag unmask, cold fallback branch, NaN canonicalizer, re-tag). Tracking taint per record field or clearing taint on typed `[f64]`/`[int]` array loads drops ~28 insns/op to 1–2 insns/op (**~6x–10x** reduction, pushing `glued` and `rain` **faster than C++ native on Core-0**).
2. **P1 — Allow `NodeKind::RecordGet` in `ssa_flat_else.rs` (`is_prefix_node`)**:
   - Accepting pure `RecordGet` before `ArrayGet`/`ArraySet` inside `else #outOfBounds` regions unlocks automatic flat-array fusion without manual SoA field hoisting.
3. **P1 — SIMD Auto-Vectorization of Flat `[f64]` Loops & Hardware `vsqrtsd`**:
   - Lowering `sqrt(x)` directly to x86-64 `vsqrtsd` and vectorizing contiguous `[f64]` loops in `integrate_linear` and `solve_glue_and_fracture` (4-wide AVX2 `vfmadd231pd`) matches Jolt's SIMD throughput.
4. **P2 — Parallel Graph-Colored PGS Solver (`ParFork` / `><`) on `N >= 4` Cores**:
   - `ContactArena.color` already partitions contacts into 4 disjoint color buckets (`bitAnd(a + b, 3)`). Once `zedc` supports parallel array slice scatter/gather over disjoint indices without CoW aliasing, dispatching each color bucket across `><` workers will scale PGS linearly on `4..16` cores without Jolt's mutex contention.
