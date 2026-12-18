# `bvh_raytrace`

**Pure-Zed Spatial SAH BVH Builder + Iterative Stack-Based Ray-AABB Slab Test & Möller–Trumbore Ray-Triangle Intersection Shootout vs C11 `-O3 -march=native`.**

Builds a flat-array Structure-of-Arrays (SoA) Bounding Volume Hierarchy over `2,048` deterministic 3D triangles using 3-plane exact Surface Area Heuristic (SAH) splits along the longest centroid axis, then traces `N` deterministic camera rays (`default N = 65,536`) with branchless Kay–Kajiya ray-AABB slab tests (front-to-back near-child-first ordering) and Möller–Trumbore ray-triangle intersections using a preallocated `RC == 1` 64-entry iterative stack (**zero heap allocation during ray traversal** and **zero `RC=2` `.set`/`.pop` fallback captures**).

## Build & Run
```bash
# C11 reference
gcc -std=c11 -O3 -march=native -ffp-contract=off -Wall -Wextra -Werror c/main.c -lm -o bvh_raytrace_c
./bvh_raytrace_c 65536

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc run --dot-assign zed/main.zed -- 65536
zedc build --dot-assign --strip --no-dwarf --opt release -o bvh_raytrace_zed zed/main.zed
zedc check-exe --dot-assign bvh_raytrace_zed zed/main.zed
./bvh_raytrace_zed 65536

# Core-0 Hardware-PMU 1x -> 8x scaling (8,192 -> 65,536 rays)
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 8192 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Hit Counts & `<= 1e-12` Distance Checksum Parity)
- `N = 8192`: `rays=8192 tris=2048 nodes=1399 hits=5322 dist_sum=86297.680177 chk=8930b39ba49c98c1`
- `N = 65536`: `rays=65536 tris=2048 nodes=1399 hits=42680 dist_sum=695021.983918 chk=95dca19b3dbbfb78`
- `N = 131072`: `rays=131072 tris=2048 nodes=1399 hits=85224 dist_sum=1387164.727843 chk=cadb1bc188d2d9ae`

## Measured Baselines & Compiler / SROA Notes

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native` (`N = 16,384` rays, 9-run median) | `115.229 ms` (`0.14 Mrays/s`) |
| C11 `-O3 -march=native` (`N = 131,072` rays, 9-run median) | `864.993 ms` (`0.15 Mrays/s`) |
| C11 `1x -> 8x` Scaling Ratio (`16,384 -> 131,072` rays) | `7.51x` (linear `O(N)`) |
| Zed `--opt release` AOT (`N = 65,536` rays) | Pending full-RAM `zedc` runner (not fabricated) |
| Stripped AOT ELF Size | Pending full-RAM `zedc` runner (`< 1 MB` target) |

### Compiler / SROA & Perceus Reuse Architecture
- **Zero Per-Ray Heap Allocation**: `run_raytrace` allocates one 64-entry traversal stack `stk` before the ray loop and threads it as a uniquely-owned (`RC == 1`) accumulator through `trace_ray`, writing child node indices in place via `set_i(s, sp, child)` (`s.set(i, v) else #outOfBounds -> []`, zero receiver capture).
- **SoA Layout & Precomputed Triangle Edges**: `Mesh` stores `v0`, `e1 = v1 - v0`, and `e2 = v2 - v0` in separate flat `[f64]` arrays so `moller_trumbore` performs zero edge subtractions and avoids boxed triangle-struct indirections.
- **Flat-Array Iterative SAH Builder**: `build_bvh` preallocates fixed-size SoA node arrays (`MAX_NODES = 4096`) and a 64-entry build worklist, performing in-place Lomuto partitioning (`RC == 1`) with 3-plane exact SAH evaluation (`0.25`, `0.50`, `0.75` along the longest centroid axis) without allocating per-node bin arrays.
- **Expected `zedc` Codegen Hotspots**: Inlining `aabb_slab_tmin` and `moller_trumbore` into `trace_ray`, SROA on `(stk1, t)` tuple return, and bounds-check elimination on `get_f`/`get_i` inside the hot traversal loop are the primary levers for matching or beating C11 `-O3 -march=native`.
