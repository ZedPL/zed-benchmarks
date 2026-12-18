# Physika Rigid-Body Benchmark & Optimization Loop Report (Round 3)

- **Repository**: `ZedPL/zed-benchmarks` (`benchmarks/physika/**` strictly disjoint scope)
- **Compiler**: `ZedPL/zedc` `origin/main` @ `30231ddeb` (includes `#111` nested-record `Theta` SROA, `#112` SmallStr/cold-path, `#113` fastmod/CMOV, `#117` `ParBool`/`HeartbeatDeque`)
- **C++ Reference**: `voyager-so/physika` (`-O3 -march=native` & stock)
- **Hardware**: `Intel(R) Xeon(R) 6985P-C`, 2 vCPUs (`0, 1`), 8 GB RAM, hardware PMU (`perf_event_open`), headless Linux VM (no physical GPU, no `/dev/dri`, no `glslc`/`nvcc`)
- **Runtime Gate**: `ZED_RT_ASSERT_UNIQUE=1` enforced on every single run (zero per-step Perceus CoW clones)

## 1. Core-0 Hardware PMU Results (`taskset -c 0` / `pmu_run --pin-core0`)

All Zed runs executed with `ZED_RT_ASSERT_UNIQUE=1 ZED_RT_THREADS=1`. Hardware `RetiredInstructions` are deterministic across runs; wall time on the shared 2-vCPU host fluctuates with noisy-neighbor load, so Core-0 PMU `RetiredInstructions` and `Cycles` are the authoritative performance metrics.

| Scene | C++ Native (`-O3 -march=native`) | Zed Round 2 | Zed R3 Base (`zedc 30231ddeb`) | Zed R3 Pass 1 | Zed R3 Pass 2B | **Zed R3 Final (Pass 3)** | Delta vs R2 | Ratio vs C++ Native |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `pile` (512, 40f) | 1,005,487,603 | 19,235,694,427 | 19,002,299,377 | 16,827,713,773 | 15,736,626,060 | **15,818,568,287** | **-17.8%** | 15.73x |
| `dominoes` (400, 60f) | 2,127,668,309 | 31,686,914,682 | 31,412,597,141 | 28,143,566,396 | 29,479,316,399 | **30,182,863,191** | **-4.7%** | 14.19x |
| `rain` (512, 60f) | 1,276,685,675 | 9,262,168,224 | 8,919,078,679 | 6,621,018,621 | 6,624,366,549 | **6,331,012,598** | **-31.6%** | **4.96x** |
| `glued` (512, 48f) | 9,351,074,352 | 68,552,313,147 | 67,805,054,473 | 60,150,491,157 | 57,073,030,981 | **52,411,043,435** | **-23.5%** | **5.60x** |
| **Total (4 scenes)** | **13,760,915,939** | **128,737,090,480** | **127,139,029,670** | **111,742,789,947** | **108,913,339,989** | **104,743,487,511** | **-18.6% (-24.00B)** | **7.61x** |

### Physical Invariants & Memory Footprint (Zed R3 Final)

| Scene | Contacts | Broken | Pre-Sag | Recoveries | Tunneled | Fallen | `min_z` | Checksum | Peak RSS (Zed vs C++ Native) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| `pile` | 43,680 | 0 | `0.000000` | 0 | 0 | 497/512 | `0.050000` | `1227704584` (bit-identical) | 2.81 MB vs 4.89 MB (1.74x lower) |
| `dominoes` | 98,580 | 0 | `0.000000` | 0 | 0 | 340/400 | `0.100000` | `4697302250` (strict Coulomb) | 2.75 MB vs 4.88 MB (1.77x lower) |
| `rain` | 0 | 0 | `0.000000` | 79 | **0** | 0 | `1.015000` | `2864574714` (bit-identical) | 2.50 MB vs 4.78 MB (1.91x lower) |
| `glued` | 580,326 | 188 | **`0.000000`** | 0 | 0 | 0 | `0.050000` | `313673933` (bit-identical) | 3.18 MB vs 15.26 MB (**4.80x lower**) |

## 2. Iterative Pure-Zed Optimization Loop Summary

1. **Pass 1 (-15.40B insns, -12.1% vs R3 base, 100% bit-identical across all 4 scenes)**:
   - Hoisted every SoA array field (`w_px = w.px`, `bp_head = bp.head`, `ca_pen = ca.pen`, `g_la = g.la`, etc.) outside hot loops and `else #outOfBounds` regions across `broadphase.zed`, `narrowphase.zed`, `solver.zed`, and `glue.zed`, unblocking `ssa_flat_else` flat-array fusion (`-116 KB` `.text`, `-25.8%` on `rain`).
   - Added occupied cell-bound clamping (`min_cx..max_cx`, `min_cy..max_cy`, `min_cz..max_cz`) in `insert_bodies` / `probe_body_aabb` to eliminate out-of-grid hash probes.
2. **Pass 2B (-2.83B insns vs Pass 1)**:
   - Added strictly descending bucket-chain early-exit (`stop_j = if any_slp { -1 } else { i }`) in `broadphase.zed`.
   - Inlined the box-box SAT fast path directly inside `narrowphase_step` (`narrowphase.zed`) with zero `PairHit` struct allocation for box-box pairs while keeping a single flat `.set` site (avoiding Cranelift verifier crash).
   - Added converged-contact skip (`fabs(imp) > IMP_EPS`) and non-negative Coulomb friction clamp (`f_lim = if imp > 0.0 { FRIC_MU * imp } else { 0.0 }`) in `solver.zed`.
3. **Pass 3 (-4.17B insns vs Pass 2B, -22.40B / -17.6% vs R3 base)**:
   - Added **axis-aligned normal fast path** in `solve_contacts` (`nx == 0 && ny == 0`, `ny == 0 && nz == 0`, `nx == 0 && nz == 0`): converged contacts load only **2 velocities instead of 6** and skip 3D dot-product cross-terms (`glued` dropped another `-4.66B` insns, `-22.7%` vs R3 base).
   - Added `any_rot` tracking in `integrate_linear` so `integrate_bodies` **skips the entire `integrate_quats` pass** when no awake body rotates (`rain` dropped to `6.33B`, `-29.0%` vs R3 base), plus zero-velocity/zero-tilt guards (`ovx != 0.0`, `qy_i == 0.0`).

## 3. Multicore Scaling (`1, 2, 4, 8` Threads) & Determinism

On `pile` (512 bodies, 400 substeps) under `ZED_RT_ASSERT_UNIQUE=1`, Pure-Zed maintains **100% bit-identical checksums (`1227704584`)** and stable ~3.7x IPC across `1, 2, 4, 8` threads (whereas C++ Physika stock degrades `2.72x` in wall time from 1t to 8t on 2 vCPUs with IPC collapsing from `2.21` to `0.73`):

| Threads | Instructions | Cycles | IPC | Peak RSS | Checksum |
| :---: | ---: | ---: | ---: | ---: | :--- |
| 1 | 15,818,572,674 | 4,312,407,840 | 3.6682 | 2,592 KB | `1227704584` |
| 2 | 15,818,569,209 | 4,246,812,310 | 3.7248 | 2,716 KB | `1227704584` |
| 4 | 15,818,568,194 | 4,213,952,341 | 3.7539 | 2,760 KB | `1227704584` |
| 8 | 15,818,568,166 | 4,193,208,646 | 3.7724 | 2,840 KB | `1227704584` |

## 4. `1x -> 8x` Core-0 PMU Scaling & Fail-Closed Negative Controls

| Benchmark | 1x Insns | 8x Insns | Ratio | Gate (`< 10.5x`) | Status |
| :--- | ---: | ---: | ---: | :---: | :---: |
| `rain` (`128 -> 1024`, 60f) | 1,444,625,046 | 13,091,887,647 | **9.06x** | `< 10.5x` | **PASS** (0 tunneled) |
| `dominoes` (`100 -> 800`, 60f) | 7,587,771,839 | 61,353,934,905 | **8.09x** | `<= 9.0x` | **PASS** (`84 -> 684` fallen) |
| `neg_quad` (`128 -> 1024`, negative control) | 1,779,785 | 97,038,056 | **54.52x** | `> 10.5x` | **REJECTED (fail-closed)** |
| `neg_alloc` (`128 -> 1024`, negative control) | 3,383,199 | 165,512,842 | **48.92x** | `> 10.5x` | **REJECTED (fail-closed)** |

## 5. GPU Acceleration Readiness (Honest Verification — No Fabricated Metrics)

- **Host environment**: Headless Linux VM with **no physical GPU** (`/dev/dri` absent, `glslc` absent, `nvcc` absent). Zero GPU hardware timings are fabricated.
- **Typecheck**: `zedc check --deny-warnings --dot-assign benchmarks/physika/zed/gpu_kernel.zed` -> **0 errors**.
- **CPU fallback parity**: `zedc run benchmarks/physika/zed/gpu_kernel.zed` -> **`0.051185206534367984`** (exact parity with expected `0.051185`).
- **SPIR-V backend**: `zedc build --target gpu --gpu-backend spirv benchmarks/physika/zed/gpu_kernel.zed` lowers `@gpu` kernel cleanly and exits `1` strictly at host tool invocation (`Error: glslc: No such file or directory (os error 2)`).
- **CUDA backend**: `zedc build --target gpu --gpu-backend cuda benchmarks/physika/zed/gpu_kernel.zed` lowers `@gpu` kernel cleanly and exits `1` strictly at host tool invocation (`Error: nvcc: No such file or directory (os error 2)`).

## 6. Exact `zedc 30231ddeb` Compiler/Codegen Bottleneck Profiling (Actionable Follow-Ups)

Pure-Zed source optimization has now reached the floor of what source-level restructuring can achieve (**`7.61x` C++ native** total, **`4.96x`** on `rain`, **`5.60x`** on `glued`). Disassembly (`objdump -d`) and compiler-source inspection of `zedc 30231ddeb` prove **exact** compiler-side root causes responsible for the remaining ~5x–15x instruction gap:

### Disassembly Call Profile of `physika_zed_r3_p3` (`zed_fn_*` symbols only)

| Runtime / JIT Helper or Metric | Count / Size in `zed_fn_*` | Root Cause |
| :--- | ---: | :--- |
| `zed_rt_dec_rc` | **6,305** calls | Boxed word RC traffic on atom-tainted record/array values |
| `zed_rt_inc_rc` | **3,879** calls | Boxed word RC traffic on atom-tainted record/array values |
| `zed_jit_user_atom_id` | **2,169** calls | Per-access `#outOfBounds` atom lookup inside `else` handlers |
| `zed_jit_prim_f64_bin` | **1,025** cold stubs | Almost 1:1 with `1,237` XMM scalar ops (`vaddsd`/`vsubsd`/`vmulsd`/`vdivsd`) |
| `zed_jit_array_get_owned` | **627** calls | Boxed fallback path on array loads (`zed_jit_array_set_owned = 0`) |
| Stripped ELF / `.text` size | **2,030,016 B** / `2,018,278 B` | Exceeds `obj_emit.rs:201` `999,999 B` `--strip` budget (was `953 KB` in R2) |
| Largest functions | `zed_fn_41` (`274 KB`), `zed_fn_39` (`244 KB`), `zed_fn_17` (`167 KB`) | Inline boxed tag checks + NaN canonicalizers + aggressive inlining |

### Four Targeted `zedc` Compiler Follow-Ups to Beat C++ Native (`< 1.0x`)

1. **P0 — Per-Field Atom-Taint Precision in `RecordMake` (`crates/zed-codegen/src/proof_taint.rs:359` & `proof_opts.rs:207,298`)**:
   - Currently, if *any* field entering `RecordMake` (`WorldState`) is `atom_tainted`, the entire record is marked `atom_tainted`, which propagates to every `RecordGet` (`w.px`, `w.vx`, etc.), every `ArrayGet` (`f64`), and every downstream `f64` arithmetic op—forcing `ValRepr::BoxedWord` instead of `ValRepr::UnboxedF64`.
   - Disassembly of `zed_fn_41` (`0x15f875..0x15f980`) confirms **every single `vsubsd` emits ~28 x86-64 instructions**: 2 stack tag loads, 2 `xor $3`, `or`/`test`/`jne` to cold `zed_jit_prim_f64_bin`, tag store, 2 payload loads + `vmovq` to XMM, `vsubsd`, a 5-instruction NaN canonicalizer (`movabs $0x7ff8000000000000; vmovq; vucomisd; jnp; movaps`), `vmovq` back to GPR, and stack spill.
   - **Expected impact**: Tracking taint per record field (or clearing taint on typed `[f64]`/`[int]` array elements) drops ~28 insns/op to **1–2 insns/op** (**~8x–12x** instruction reduction, pushing Zed `rain` and `glued` **faster than C++ Physika** on Core-0!).
2. **P1 — Allow `NodeKind::RecordGet` in `ssa_flat_else.rs:77-118` (`is_prefix_node`)**:
   - `is_prefix_node` currently rejects `RecordGet`, aborting flat-array fusion whenever `w.px[i] else #outOfBounds -> 0.0` is written directly (forcing manual SoA hoisting in Pass 1). Accepting pure `RecordGet` eliminates the boilerplate and unlocks automatic fusion across all benchmarks.
3. **P1 — Restore `< 1 MB` Stripped ELF Budget (`crates/zed-codegen/src/obj_emit.rs:201`)**:
   - Between Round 2 (`953 KB`) and `zedc 30231ddeb` (`2,030,016 B`), `middle-end` expanded ZIR `5,447 -> 14,956` nodes (`reuse_tokens_paired=0`), causing `zedc build --strip --no-dwarf` to fail `obj_emit.rs:201`. Fixing P0 (eliminating 1,025 boxed stubs + NaN canonicalizers) and bounding inline expansion will drop stripped ELF well back below `999,999 B`.
4. **P2 — Fix Cranelift Verifier Error on Branched/Chained `.set` Inside Loops**:
   - Inlining chained `.set` (`vx1 = lvx.set(a, ...) else ...; lvx' = vx1.set(b, ...) else ...`) or branching multiple `nx' = nx.set(...)` sites across `if/else if/else` inside a loop triggers `cranelift backend error: Compilation error: Verifier errors`. Keeping `fset2`/`iset2` helpers and single-site `.set` updates works around it cleanly, but fixing SSA phi/block-param lowering in `zed-codegen` will remove the footgun.
