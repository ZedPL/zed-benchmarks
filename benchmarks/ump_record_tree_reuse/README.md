# `ump_record_tree_reuse`

**Unified Memory Plan — Perceus `TryReuse` + `DismantleTake` Functional Tree Rebuild.**

Performs `n` functional rebuild passes over a uniquely owned binary tree (`rc == 1`), dismantling each node and reconstructing an updated tree in place via Perceus reuse tokens, paired with a naive C11 functional `malloc`/`free` tree rebuild baseline.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_record_tree_reuse_c
./ump_record_tree_reuse_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_record_tree_reuse_zed zed/main.zed
zedc check-exe --dot-assign ump_record_tree_reuse_zed zed/main.zed
./ump_record_tree_reuse_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 nodes=31 sum=21049744`
- `N = 16384` (`bench_n`): `n=16384 nodes=31 sum=15906503`

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 7.521 ms |
| Zed `--opt off` AOT (`N = 16,384`) | 37.694 ms |
| Zed `--opt release` AOT (`N = 16,384`) | 39.570 ms |
| Rel / Off Ratio | 1.050x |
| Zed `--opt release` / C11 `-O3` | 5.26x |
| Core-0 PMU Retired Instructions (`2,048 -> 16,384`) | `51,171,446 -> 408,912,013` (7.99x) |
| Core-0 PMU Heap Bytes (`2,048 -> 16,384`) | `4,575,160 -> 36,573,112 B` (7.99x) |
| Stripped AOT ELF Size | 235,808 B (230 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
