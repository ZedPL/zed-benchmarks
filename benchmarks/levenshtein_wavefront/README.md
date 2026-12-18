# Staged 2D Levenshtein DP & Anti-Diagonal Wavefront Shootout

Apples-to-apples Core-0 Hardware-PMU shootout (DOCS/TODO §2 & §9.5) comparing
idiomatic pure-Zed staged 2D Levenshtein DP (`O(min(m, n))` ring-2 row wavefront
and `O(min(m, n))` ring-3 anti-diagonal wavefront with `RC == 1` in-place reuse)
against idiomatic C11 (`gcc -O3 -march=native -std=c11`).

## Architecture

- **`zed/dp_ring2.zed`**: Swaps `(a, b)` when `m < n` so both rolling buffers
  have length `min(m, n) + 1`, alternating `(prev, curr)` in place via `.set(...)`
  with zero per-row heap allocations under `ZED_RT_ASSERT_UNIQUE=1`.
- **`zed/dp_antidiag.zed`**: Sweeps anti-diagonals `d = i + j` (`0..=m+n`) with
  peeled `i == 0` / `j == 0` boundaries so the interior wavefront kernel is
  branch-free, rotating three `RC == 1` buffers of length `min(m, n) + 1` in place.
- **`c/main.c`**: Idiomatic C11 `-O3 -march=native` mirror of both formulations.
- **`zed/neg_controls.zed`**: Fail-closed `O(N^2)` (`quad`) and `O(N)` heap
  (`alloc`) negative controls proving Core-0 PMU catches regressions.

## Stripped AOT ELF Binary Sizes (`< 1 MB` Budget)

| Binary | Compiler / Flags | Size (bytes) | `< 1 MB` Gate |
| :--- | :--- | ---: | :--- |
| `lev_c` | `gcc -O3 -march=native -std=c11` | 20,776 | PASS |
| `lev_zed` | `zedc build --strip --dot-assign` | 345,056 | **PASS** |
| `neg_controls` | `zedc build --strip --dot-assign` | 243,640 | **PASS** |

## Exact Distance Parity (`--test` & `all`, `ZED_RT_ASSERT_UNIQUE=1`)

Both `--test` (12 edge cases: `empty_empty`, `empty_nonempty`, `nonempty_empty`,
`identical`, `classic`, `single_diff`, `single_same`, `transpose`,
`prefix_suffix`, `reversed`, `asym_lt 17x63`, `asym_gt 63x17`) and `all`
(`ring2 4096x256 = 3840`, `antidiag 4096x256 = 3840`, `square 1024x1024 = 546`)
produce `0`-byte `diff -u` between `lev_c` and `ZED_RT_ASSERT_UNIQUE=1 lev_zed`.

## Core-0 Hardware-PMU Shootout: Pure Zed vs C11 `-O3 -march=native`

Measured via `ZED_BENCH_REQUIRE_PMU=1 pmu_run` pinned to Core 0
(`sched_setaffinity`, `PERF_COUNT_HW_INSTRUCTIONS` & `PERF_COUNT_HW_CPU_CYCLES`):

| Workload | C11 Insn | Zed Insn | Zed/C | C11 Cyc | Zed Cyc | Zed IPC | Zed RSS |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `ring2` (4096x256) | 15,957,774 | 226,930,966 | 14.22x | 5,605,564 | 36,733,727 | 6.18 | 436 KB |
| `antidiag` (4096x256) | 21,265,818 | 404,414,537 | 19.02x | 4,122,997 | 62,697,995 | 6.45 | 420 KB |
| `square` (1024x1024) | 36,917,980 | 627,608,947 | 17.00x | 9,183,122 | 101,979,056 | 6.15 | 424 KB |
| `all` | 73,907,426 | 1,258,289,940 | 17.03x | 17,989,733 | 198,654,439 | 6.33 | 424 KB |

## Core-0 Hardware-PMU `1x -> 8x` Scaling & Negative Controls

| Workload / Control | `1x` Insn | `8x` Insn | Insn Ratio | Cyc Ratio | Gate |
| :--- | ---: | ---: | ---: | ---: | :--- |
| `ring2` (512x256 -> 4096x256) | 28,573,484 | 226,932,193 | **7.94x** | 7.30x | **PASS (`<= 9.0x`)** |
| `antidiag` (512x256 -> 4096x256) | 50,795,945 | 404,415,798 | **7.96x** | 7.75x | **PASS (`<= 9.0x`)** |
| `neg quad` (64 -> 512) | 16,661,025 | 1,052,796,059 | **63.19x** | 57.11x | **FAIL-CLOSED (> 10.5x)** |
| `neg alloc` (32 -> 256) | 472,857 | 2,463,174 | **5.21x** | 1.69x | **FAIL-CLOSED (> 1.5x)** |

## Usage

```sh
make ZEDC=/path/to/zedc test bench scale neg
```
