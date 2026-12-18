# `hash_graph_shootout` — Robin-Hood Hash Table + CSR BFS & PageRank Shootout

Two hot systems data-structure and graph kernels implemented in idiomatic pure Zed with Perceus `RC=1` in-place array updates (`arr.set(i, v) else #outOfBounds -> []`, zero `RC=2` fallback captures) alongside a bit-exact C11 `-O3 -march=native` reference.

## Workloads

1. **Kernel A — Robin-Hood Open-Addressing Integer Hash Table (`run_robin_hood`)**:
   - Power-of-two capacity (`cap >= 2 * N`, load factor `<= 50%`) backed by 3 parallel flat `[int]` arrays (`keys`, `vals`, `dists`, where `dists[i] = -1` marks empty slots) with zero struct boxing.
   - Inserts `N` deterministic keys (including duplicates and collisions) with Robin-Hood probe-sequence-length (PSL) stealing, deletes every 4th key via tombstone-free backward-shift deletion, and executes `2 * N` lookups with early-exit PSL termination (`sd < 0 || d > sd`), accumulating a 56-bit rolling checksum `rh_chk`.
2. **Kernel B — CSR-Graph BFS + Iterative Fixed-Point PageRank (`run_csr_bfs`, `run_csr_pagerank`)**:
   - Deterministic `N`-vertex, `4 * N`-edge directed graph (`seed = 42`) stored in Compressed Sparse Row (`row_ptr`, `col_idx`) arrays.
   - Executes single-source BFS from vertex `0` using pre-allocated `RC=1` `dist` and `queue` arrays (`bfs_reach`, `bfs_max`, `bfs_sum`), followed by `20` fixed-point PageRank power iterations (`SCALE = 1_000_000`, `damping = 85/100`) using ping-pong `rank`/`next_rank` array reuse (zero per-iteration array allocation), emitting `pr_max` and 56-bit rolling checksum `pr_chk`.

## Build & Run

```bash
# C11 reference (-O3 -march=native)
gcc -std=c11 -O3 -march=native -flto -ffp-contract=off -Wall -Wextra -Werror c/main.c -o bench_c
strip --strip-all bench_c
./bench_c 8192

# Pure Zed (requires zedc in PATH)
zedc check --deny-warnings --dot-assign zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc run --dot-assign zed/main.zed -- 8192
zedc build --opt release --dot-assign zed/main.zed -o bench_zed
strip --strip-all bench_zed
./bench_zed 8192
```

## Measurements (Core-0 Hardware PMU, `pmu_ok=1`, `pin_core0=1`)

- **C11 Compiler**: `gcc (Debian 12.2.0-14+deb12u1) 12.2.0`, `-std=c11 -O3 -march=native -flto -ffp-contract=off -Wall -Wextra -Werror`
- **C11 Stripped ELF Size**: `14,528` bytes (`< 1 MB`)
- **Zed AOT Status**: Pending (`zedc` is not installed in `PATH` and container RAM `41 MiB` available / `0 B` swap blocks compiling `zedc` from source; zero fabricated numbers).

| `N` | Canonical Bit-Exact Output | C11 Median (ms) | C11 Instructions | C11 Cycles | C11 IPC | Zed AOT |
| ---: | :--- | ---: | ---: | ---: | ---: | :--- |
| 4,096 | `n=4096 rh_ins=3665 rh_del=995 rh_hits=3515 rh_chk=3af4c4283aaea0 bfs_reach=4096 bfs_max=10 bfs_sum=24404 pr_max=2430859 pr_chk=5abb18e31ca6a8` | 1.653 | 4,709,047 | 2,857,983 | 1.6477 | Pending |
| 8,192 | `n=8192 rh_ins=7307 rh_del=2007 rh_hits=6968 rh_chk=40cd536cab5318 bfs_reach=8192 bfs_max=9 bfs_sum=52859 pr_max=3000378 pr_chk=06ad03942410bc` | 2.394 | 8,963,033 | 4,618,366 | 1.9407 | Pending |
| 32,768 | `n=32768 rh_ins=29177 rh_del=8002 rh_hits=28044 rh_chk=1f298124903b30 bfs_reach=32768 bfs_max=11 bfs_sum=244744 pr_max=2710839 pr_chk=c4c846a2da61f6` | 8.299 | 34,540,342 | 17,335,570 | 1.9925 | Pending |

- **`1x -> 8x` Instruction Scaling (`4096 -> 32768`)**: `7.33x` (linear `O(N)` scaling).

## Perceus `RC=1` & Codegen Findings

1. **Zero `RC=2` Fallback Captures**: Every `arr.set(idx, val)` in `rh_insert`, `rh_delete`, `run_csr_bfs`, and `pagerank_step` uses `else #outOfBounds -> []` rather than returning the receiver array (`else #outOfBounds -> arr`), preventing the `ElseHandle` region from retaining a second reference and keeping `ZED_RT_ASSERT_UNIQUE=1` in-place mutation valid.
2. **Ping-Pong Buffer Reuse in `run_csr_pagerank`**: `pagerank_step` borrows `cur` read-only and mutates `nxt` uniquely at `RC=1`, then swaps `cur' = updated; nxt' = cur;` across all 20 iterations with zero per-iteration array allocation.
3. **Key Codegen Targets for `zedc` Parity (`<= 1.00x` vs C11)**:
   - **Loop-Range `bounds_elim`**: Inside `rh_insert`/`rh_delete`/`rh_lookup` (`idx = bitAnd(idx + 1, mask)` where `mask = cap - 1` and `cap == keys.len == vals.len == dists.len`), proving `0 <= idx < arr.len` eliminates `#outOfBounds` `ElseHandle` dispatch on every probe step. Similarly, `0 <= i < n` in `pagerank_step` and `start <= e < end <= col_idx.len` in CSR edge loops are prime targets for `bounds_elim`.
   - **Tuple-Return Unpacking (`interproc_sroa`)**: `rh_insert` and `rh_delete` return `([int], [int], [int], int)` to `run_robin_hood`; inlining or scalarizing the 4-tuple return avoids per-operation tuple heap traffic.
   - **Power-of-Two `div` Lowering**: Lowering `h div HASH_SHIFT` (`HASH_SHIFT = 16`) and `nrng div HASH_SHIFT` to logical right-shift `shr` avoids `idiv` in the hot probe/generator loops.
