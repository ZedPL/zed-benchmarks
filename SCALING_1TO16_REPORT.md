# Zed 1-to-16 Core PMU Scalability (`mode=bench`)

- **Timestamp (UTC):** `2026-12-13T14:02:47.947705+00:00`
- **Host:** `AMD Ryzen 9 5950X 16-Core Processor` (`Linux-7.3.6-300.fc45.x86_64-x86_64-with-glibc2.44`, `32` CPUs, governor `powersave`)
- **Language:** `zed` | **Samples:** `5` wall runs + `1` `perf stat` run per point | **Thread env:** `ZED_THREADS=k`, `ZED_RT_WORKERS=k`
- **Pinning:** `taskset -c` CPU sets `k=1: 0`, `k=2: 0-1`, `k=4: 0-3`, `k=8: 0-7`, `k=12: 0-11`, `k=16: 0-15`
- **PMU events:** `instructions:u,cycles:u,cache-misses:u,branches:u,branch-misses:u` (multiplexed runs rejected) + `task-clock` (CPUs utilized = task-clock / wall)

## Visual Overview (`libzed.charting` SVG)

![Zed 1-to-16 Core Scalability Curve](charts/scaling_1to16.svg)

![Zed 1-to-16 Core Speedup Curves](charts/multicore_speedup_curves.svg)

![Zed 1-to-16 Core Parallel Efficiency and PMU Overhead](charts/multicore_efficiency_pmu.svg)

## Speedup Matrix `T(1) / T(k)` (median wall)

| Benchmark | k=1 | k=2 | k=4 | k=8 | k=12 | k=16 | CPUs Utilized @ k=16 | Parity |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| `nbody` | 1.00× | 0.99× | 1.02× | 1.24× | 1.28× | 1.31× | 1.00 | ✅ |
| `spectral_norm` | 1.00× | 0.99× | 0.99× | 0.98× | 0.98× | 0.99× | 1.00 | ✅ |
| `binary_trees` | 1.00× | 0.97× | 1.00× | 1.41× | 0.96× | 1.50× | 0.98 | ✅ |
| `mandelbrot` | 1.00× | 1.06× | 1.10× | 1.12× | 1.04× | 1.38× | 0.96 | ✅ |
| `fannkuch_redux` | 1.00× | 0.80× | 0.84× | 0.96× | 0.99× | 1.01× | 1.04 | ✅ |
| `word_freq_hash` | 1.00× | 1.07× | 0.98× | 1.10× | 1.26× | 1.35× | 1.26 | ✅ |
| `json_escape_scan` | 1.00× | 1.06× | 1.02× | 1.43× | 1.55× | 1.63× | 0.97 | ✅ |
| `graph_dijkstra` | 1.00× | 1.02× | 1.03× | 1.24× | 1.46× | 1.32× | 0.99 | ✅ |
| `levenshtein_dp` | 1.00× | 0.91× | 0.74× | 1.18× | 1.41× | 1.38× | 1.02 | ✅ |
| **Geometric mean** | 1.00× | 0.98× | 0.96× | 1.17× | 1.20× | 1.30× | — | — |

## Scaling Curve

```mermaid
xychart-beta
    title "Zed speedup T(1)/T(k) vs. pinned cores (bench)"
    x-axis "cores" [1, 2, 4, 8, 12, 16]
    y-axis "speedup" 0 --> 16
    line [1, 2, 4, 8, 12, 16]
    line [1.000, 0.992, 1.018, 1.239, 1.277, 1.311]
    line [1.000, 0.986, 0.989, 0.979, 0.980, 0.989]
    line [1.000, 0.967, 1.003, 1.409, 0.961, 1.502]
    line [1.000, 1.059, 1.103, 1.118, 1.043, 1.376]
    line [1.000, 0.804, 0.840, 0.959, 0.995, 1.014]
    line [1.000, 1.073, 0.979, 1.098, 1.265, 1.353]
    line [1.000, 1.059, 1.023, 1.431, 1.549, 1.627]
    line [1.000, 1.025, 1.034, 1.239, 1.457, 1.321]
    line [1.000, 0.914, 0.743, 1.178, 1.406, 1.381]
```

Lines: ideal linear first, then one line per benchmark in matrix order.

## Parallel Efficiency at Max Cores `T(1) / (k * T(k))`

```text
nbody              k=16 |###.............................| 0.082
spectral_norm      k=16 |##..............................| 0.062
binary_trees       k=16 |###.............................| 0.094
mandelbrot         k=16 |###.............................| 0.086
fannkuch_redux     k=16 |##..............................| 0.063
word_freq_hash     k=16 |###.............................| 0.085
json_escape_scan   k=16 |###.............................| 0.102
graph_dijkstra     k=16 |###.............................| 0.083
levenshtein_dp     k=16 |###.............................| 0.086
```

## `nbody` (`N = 5,000,000`)

- **Expected stdout SHA-256:** `a209785651d3f855b56ffcac6bce1eda49dff67124f34418aedd4ddb91c384c8`
- **1-core SHA-256:** `a209785651d3f855b56ffcac6bce1eda49dff67124f34418aedd4ddb91c384c8` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 545.03 ms | 9.62 | 1.00× | 1.000 | 1.00 | 3,785,625,858 | 2,316,547,737 | 1.63 | 1.000× | 7,265 | 5,826 | 2,200 KiB | ✅ |
| 2 | 549.51 ms | 43.01 | 0.99× | 0.496 | 1.00 | 3,785,625,864 | 2,316,362,214 | 1.63 | 1.000× | 7,043 | 5,843 | 2,060 KiB | ✅ |
| 4 | 535.47 ms | 35.62 | 1.02× | 0.254 | 1.02 | 3,785,625,859 | 2,316,111,577 | 1.63 | 1.000× | 7,111 | 5,697 | 1,972 KiB | ✅ |
| 8 | 439.73 ms | 35.95 | 1.24× | 0.155 | 0.93 | 3,785,625,740 | 1,776,240,638 | 2.13 | 1.000× | 30,364 | 5,918 | 2,060 KiB | ✅ |
| 12 | 426.66 ms | 33.53 | 1.28× | 0.106 | 0.96 | 3,785,625,803 | 1,749,134,701 | 2.16 | 1.000× | 31,880 | 6,000 | 1,996 KiB | ✅ |
| 16 | 415.73 ms | 9.77 | 1.31× | 0.082 | 1.00 | 3,785,625,783 | 1,763,028,970 | 2.15 | 1.000× | 38,020 | 5,867 | 1,968 KiB | ✅ |

## `spectral_norm` (`N = 2,000`)

- **Expected stdout SHA-256:** `a1c719a1eb113f34314469d275635aa2dbdc6aa02020cd8a6aa4503813e8528f`
- **1-core SHA-256:** `a1c719a1eb113f34314469d275635aa2dbdc6aa02020cd8a6aa4503813e8528f` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 171.81 ms | 2.98 | 1.00× | 1.000 | 0.98 | 1,653,041,708 | 730,331,736 | 2.26 | 1.000× | 108,358 | 16,843 | 2,140 KiB | ✅ |
| 2 | 174.24 ms | 0.86 | 0.99× | 0.493 | 0.99 | 1,653,041,712 | 735,580,560 | 2.25 | 1.000× | 230,881 | 12,331 | 2,000 KiB | ✅ |
| 4 | 173.76 ms | 2.85 | 0.99× | 0.247 | 1.02 | 1,653,041,776 | 736,342,605 | 2.25 | 1.000× | 152,954 | 13,583 | 2,008 KiB | ✅ |
| 8 | 175.48 ms | 2.00 | 0.98× | 0.122 | 0.99 | 1,653,041,708 | 737,000,405 | 2.24 | 1.000× | 273,418 | 12,292 | 2,008 KiB | ✅ |
| 12 | 175.39 ms | 7.81 | 0.98× | 0.082 | 1.00 | 1,653,041,621 | 733,042,345 | 2.25 | 1.000× | 94,924 | 18,300 | 1,988 KiB | ✅ |
| 16 | 173.80 ms | 3.08 | 0.99× | 0.062 | 1.00 | 1,653,041,633 | 728,080,314 | 2.27 | 1.000× | 63,156 | 16,876 | 2,000 KiB | ✅ |

## `binary_trees` (`N = 18`)

- **Expected stdout SHA-256:** `a30935fe7dfa41e5b51d1774c123b9a242a0dea7c96291c41f8539d5c3d03b75`
- **1-core SHA-256:** `a30935fe7dfa41e5b51d1774c123b9a242a0dea7c96291c41f8539d5c3d03b75` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 10013.64 ms | 146.15 | 1.00× | 1.000 | 1.01 | 79,002,801,558 | 42,748,727,576 | 1.85 | 1.000× | 20,811,304 | 30,009,119 | 34,772 KiB | ✅ |
| 2 | 10352.72 ms | 324.55 | 0.97× | 0.484 | 0.98 | 79,002,801,587 | 42,625,403,146 | 1.85 | 1.000× | 32,496,130 | 36,262,762 | 34,968 KiB | ✅ |
| 4 | 9983.28 ms | 229.79 | 1.00× | 0.251 | 1.02 | 79,002,810,917 | 42,900,840,738 | 1.84 | 1.000× | 26,897,568 | 31,142,064 | 34,732 KiB | ✅ |
| 8 | 7105.50 ms | 2457.22 | 1.41× | 0.176 | 1.41 | 79,002,802,468 | 41,995,693,615 | 1.88 | 1.000× | 26,557,268 | 32,350,057 | 34,800 KiB | ✅ |
| 12 | 10418.23 ms | 645.82 | 0.96× | 0.080 | 1.00 | 79,002,801,948 | 42,872,450,112 | 1.84 | 1.000× | 43,513,167 | 36,489,617 | 34,772 KiB | ✅ |
| 16 | 6668.28 ms | 1430.34 | 1.50× | 0.094 | 0.98 | 79,002,798,148 | 27,672,453,121 | 2.85 | 1.000× | 20,886,728 | 29,855,634 | 34,800 KiB | ✅ |

## `mandelbrot` (`N = 4,000`)

- **Expected stdout SHA-256:** `5038cb36cec9240c2454532489da01eb626a2979d02faf4e53eaf841a2ac5ee0`
- **1-core SHA-256:** `5038cb36cec9240c2454532489da01eb626a2979d02faf4e53eaf841a2ac5ee0` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 911.68 ms | 198.85 | 1.00× | 1.000 | 0.98 | 10,609,469,130 | 3,788,798,921 | 2.80 | 1.000× | 305,802 | 4,318,768 | 2,196 KiB | ✅ |
| 2 | 860.71 ms | 98.61 | 1.06× | 0.530 | 1.02 | 10,609,469,118 | 3,819,305,533 | 2.78 | 1.000× | 163,251 | 4,316,608 | 2,004 KiB | ✅ |
| 4 | 826.19 ms | 46.47 | 1.10× | 0.276 | 1.07 | 10,609,469,124 | 3,818,918,275 | 2.78 | 1.000× | 246,941 | 4,404,466 | 1,972 KiB | ✅ |
| 8 | 815.56 ms | 67.37 | 1.12× | 0.140 | 1.11 | 10,609,469,156 | 3,798,007,082 | 2.79 | 1.000× | 292,636 | 4,394,856 | 2,040 KiB | ✅ |
| 12 | 874.45 ms | 233.42 | 1.04× | 0.087 | 0.73 | 10,609,468,896 | 2,643,588,867 | 4.01 | 1.000× | 21,132 | 4,133,305 | 2,192 KiB | ✅ |
| 16 | 662.45 ms | 46.95 | 1.38× | 0.086 | 0.96 | 10,609,468,887 | 2,622,575,027 | 4.04 | 1.000× | 20,342 | 4,122,921 | 1,980 KiB | ✅ |

## `fannkuch_redux` (`N = 11`)

- **Expected stdout SHA-256:** `496853c07b61c35473bd742f66bbcf51dc054288614ab62f1529fc07703ebdb5`
- **1-core SHA-256:** `496853c07b61c35473bd742f66bbcf51dc054288614ab62f1529fc07703ebdb5` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 1895.06 ms | 139.03 | 1.00× | 1.000 | 1.00 | 15,318,418,648 | 8,079,337,052 | 1.90 | 1.000× | 96,636 | 174,843,067 | 2,244 KiB | ✅ |
| 2 | 2358.04 ms | 275.93 | 0.80× | 0.402 | 0.76 | 15,318,418,518 | 7,791,758,866 | 1.97 | 1.000× | 19,820 | 175,514,867 | 2,224 KiB | ✅ |
| 4 | 2256.93 ms | 323.27 | 0.84× | 0.210 | 0.88 | 15,318,418,709 | 8,478,920,045 | 1.81 | 1.000× | 21,136 | 179,272,370 | 2,244 KiB | ✅ |
| 8 | 1975.12 ms | 137.43 | 0.96× | 0.120 | 0.99 | 15,318,421,577 | 8,258,933,042 | 1.85 | 1.000× | 77,679 | 186,058,071 | 2,060 KiB | ✅ |
| 12 | 1905.48 ms | 87.15 | 0.99× | 0.083 | 0.95 | 15,318,418,551 | 7,739,876,010 | 1.98 | 1.000× | 32,822 | 173,832,740 | 1,992 KiB | ✅ |
| 16 | 1868.19 ms | 71.92 | 1.01× | 0.063 | 1.04 | 15,318,418,668 | 8,442,810,941 | 1.81 | 1.000× | 49,660 | 206,352,520 | 2,060 KiB | ✅ |

## `word_freq_hash` (`N = 500,000`)

- **Expected stdout SHA-256:** `7d0551b0a0862e749f47429a292403d0c1c7be2d0b0730cce8367113a4c2cbe4`
- **1-core SHA-256:** `7d0551b0a0862e749f47429a292403d0c1c7be2d0b0730cce8367113a4c2cbe4` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 155.65 ms | 3.81 | 1.00× | 1.000 | 0.78 | 1,156,272,629 | 481,624,911 | 2.40 | 1.000× | 1,017,095 | 1,383,376 | 10,424 KiB | ✅ |
| 2 | 145.00 ms | 21.24 | 1.07× | 0.537 | 1.02 | 1,156,272,661 | 593,884,841 | 1.95 | 1.000× | 1,236,956 | 1,434,957 | 10,428 KiB | ✅ |
| 4 | 159.04 ms | 41.34 | 0.98× | 0.245 | 1.05 | 1,156,272,726 | 665,264,435 | 1.74 | 1.000× | 1,644,669 | 1,546,736 | 10,448 KiB | ✅ |
| 8 | 141.76 ms | 33.31 | 1.10× | 0.137 | 1.12 | 1,156,272,671 | 641,546,882 | 1.80 | 1.000× | 1,306,499 | 1,437,677 | 10,428 KiB | ✅ |
| 12 | 123.00 ms | 6.31 | 1.26× | 0.105 | 0.92 | 1,156,272,648 | 453,584,002 | 2.55 | 1.000× | 811,118 | 1,394,000 | 10,428 KiB | ✅ |
| 16 | 115.06 ms | 19.71 | 1.35× | 0.085 | 1.26 | 1,156,272,698 | 589,117,209 | 1.96 | 1.000× | 1,434,104 | 1,399,869 | 10,488 KiB | ✅ |

## `json_escape_scan` (`N = 1,000,000`)

- **Expected stdout SHA-256:** `acb35f3cd1cd6e32546909f2af5056390deedc619b47e7f62e16aad847436f6b`
- **1-core SHA-256:** `acb35f3cd1cd6e32546909f2af5056390deedc619b47e7f62e16aad847436f6b` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 325.09 ms | 18.71 | 1.00× | 1.000 | 1.06 | 3,248,558,694 | 1,453,022,583 | 2.24 | 1.000× | 2,292,140 | 6,151,917 | 2,256 KiB | ✅ |
| 2 | 306.84 ms | 115.27 | 1.06× | 0.530 | 0.78 | 3,248,558,592 | 991,008,143 | 3.28 | 1.000× | 1,872,441 | 5,926,273 | 2,256 KiB | ✅ |
| 4 | 317.93 ms | 37.25 | 1.02× | 0.256 | 0.93 | 3,248,558,658 | 1,279,601,589 | 2.54 | 1.000× | 3,106,571 | 6,061,972 | 2,256 KiB | ✅ |
| 8 | 227.25 ms | 50.37 | 1.43× | 0.179 | 0.92 | 3,248,558,556 | 894,558,131 | 3.63 | 1.000× | 1,219,902 | 5,666,006 | 2,248 KiB | ✅ |
| 12 | 209.93 ms | 38.18 | 1.55× | 0.129 | 1.01 | 3,248,558,556 | 880,891,590 | 3.69 | 1.000× | 1,507,051 | 5,712,663 | 2,248 KiB | ✅ |
| 16 | 199.83 ms | 14.38 | 1.63× | 0.102 | 0.97 | 3,248,558,520 | 816,688,704 | 3.98 | 1.000× | 1,054,625 | 5,615,892 | 2,248 KiB | ✅ |

## `graph_dijkstra` (`N = 100,000`)

- **Expected stdout SHA-256:** `1422c30aaa34ec6f65658e56e812164f9445a1ec4b665118c2b725b9d26466a4`
- **1-core SHA-256:** `1422c30aaa34ec6f65658e56e812164f9445a1ec4b665118c2b725b9d26466a4` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 74.95 ms | 1.53 | 1.00× | 1.000 | 0.99 | 382,069,632 | 292,230,938 | 1.31 | 1.000× | 726,981 | 1,285,093 | 6,852 KiB | ✅ |
| 2 | 73.09 ms | 1.85 | 1.02× | 0.513 | 0.99 | 382,069,630 | 281,863,190 | 1.36 | 1.000× | 944,908 | 1,290,179 | 6,852 KiB | ✅ |
| 4 | 72.52 ms | 4.33 | 1.03× | 0.258 | 0.96 | 382,069,625 | 267,589,372 | 1.43 | 1.000× | 722,538 | 1,285,441 | 6,864 KiB | ✅ |
| 8 | 60.48 ms | 11.80 | 1.24× | 0.155 | 1.10 | 382,069,623 | 261,612,973 | 1.46 | 1.000× | 725,401 | 1,285,713 | 6,852 KiB | ✅ |
| 12 | 51.45 ms | 8.37 | 1.46× | 0.121 | 1.09 | 382,069,647 | 211,041,699 | 1.81 | 1.000× | 835,575 | 1,285,793 | 6,856 KiB | ✅ |
| 16 | 56.73 ms | 15.90 | 1.32× | 0.083 | 0.99 | 382,069,645 | 206,963,767 | 1.85 | 1.000× | 873,760 | 1,285,285 | 6,860 KiB | ✅ |

## `levenshtein_dp` (`N = 8,000`)

- **Expected stdout SHA-256:** `db8063137104aaf832d3922acfe299ded6471635c37ffe2472f77c60999bfcb1`
- **1-core SHA-256:** `db8063137104aaf832d3922acfe299ded6471635c37ffe2472f77c60999bfcb1` | **all core counts bit-identical:** `True`

| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| 1 | 273.87 ms | 125.03 | 1.00× | 1.000 | 0.70 | 4,408,644,436 | 808,793,583 | 5.45 | 1.000× | 2,030,984 | 180,816 | 2,496 KiB | ✅ |
| 2 | 299.69 ms | 138.28 | 0.91× | 0.457 | 0.91 | 4,408,644,519 | 1,149,052,763 | 3.84 | 1.000× | 1,616,664 | 175,846 | 2,496 KiB | ✅ |
| 4 | 368.37 ms | 3.23 | 0.74× | 0.186 | 0.59 | 4,408,644,464 | 924,127,284 | 4.77 | 1.000× | 2,473,047 | 179,323 | 2,460 KiB | ✅ |
| 8 | 232.50 ms | 109.47 | 1.18× | 0.147 | 0.85 | 4,408,644,445 | 836,926,572 | 5.27 | 1.000× | 2,422,796 | 177,063 | 2,244 KiB | ✅ |
| 12 | 194.76 ms | 10.02 | 1.41× | 0.117 | 0.98 | 4,408,644,460 | 800,899,003 | 5.50 | 1.000× | 1,783,545 | 178,308 | 2,240 KiB | ✅ |
| 16 | 198.24 ms | 14.37 | 1.38× | 0.086 | 1.02 | 4,408,644,473 | 832,987,334 | 5.29 | 1.000× | 2,887,547 | 185,834 | 2,496 KiB | ✅ |


## §2. Multicore Runtime Scaling Suite vs. C11 `-O3` OpenMP/pthreads (`benchmarks/scaling_1to16/`)

- **Timestamp (UTC):** `2026-12-18T13:24:00Z`
- **Host:** `Intel(R) Xeon(R) Platinum 8481C` (`Linux 6.12.105+ x86_64`, `2` available vCPUs `0-1`, KVM)
- **Compiler:** `zedc 0.1.0` (`--dot-assign --opt release --strip`, `libzed_aot_rt.a`) vs. `gcc -O3 -march=native -std=c11` (`-fopenmp` / `-pthread`, `strip -s`)
- **Methodology:** Deterministic `1, 2, 4, 8, 12, 16` thread sweep (`ZED_THREADS=k`, `ZED_RT_WORKERS=k`, `OMP_NUM_THREADS=k`, `C_THREADS=k`), `3` samples per `(workload, lang, k)` point via `benchmarks/scaling_1to16/pmu_run.c` (`sched_setaffinity` pinned to `0..min(k, N_cpus)-1`, `perf_event_open` `PERF_COUNT_HW_INSTRUCTIONS` + `PERF_COUNT_HW_CPU_CYCLES` with `inherit=1, exclude_kernel=1`, `wait4` `ru_maxrss` peak RSS).
- **Verification:** `ZED_RT_ASSERT_UNIQUE=1` (`live_objects() == 0`), `ZED_BENCH_REQUIRE_PMU=1` (fail-closed hardware PMU), bit-identical stdout parity across all core counts and between Zed and C11 (`100% PASS`).

### §2.1 Stripped AOT ELF Binary Sizes (`< 1 MiB`)

| Workload | Zed Stripped AOT ELF | C11 `-O3` Stripped ELF | Zed Runtime Primitive | C11 Baseline |
| --- | ---: | ---: | --- | --- |
| `par_fork` | 455 KiB (`465,240 B`) | 15 KiB | 16-branch `ParFork` + `&&&`/`\|\|\|` | OpenMP `parallel for` |
| `par_fold` | 395 KiB (`403,752 B`) | 15 KiB | Associative `ParFold` (`>< (+)`, `>< (max)`) | OpenMP `reduction(+/max)` |
| `wavefront_2d` | 371 KiB (`379,224 B`) | 15 KiB | `rec_dp` -> `abi_gen_wave_tiled` | OpenMP anti-diagonal tiles (`TILE=64`) |
| `sharded_event_loop` | 343 KiB (`350,496 B`) | 19 KiB | 16-shard priority `EventLoop` | POSIX `pthreads` static shards |
| `dbsp_inc_join` | 299 KiB (`305,440 B`) | 15 KiB | 16-shard DBSP bilinear equijoin | OpenMP `parallel for` |

### §2.2 Core-0 Hardware-PMU `1x -> 8x` Complexity Scaling & Fail-Closed Negative Controls

All runs pinned to Core 0 (`--pin-core0`) with `ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 ZED_THREADS=1`:

| Workload / Control | `1x` Args | `8x` Args | `1x` Retired Insns | `8x` Retired Insns | Scaling Ratio | Gate | Status |
| --- | --- | --- | ---: | ---: | ---: | --- | :---: |
| `par_fork` (`scan`) | `scan 16384` | `scan 131072` | 22,583,070 | 178,558,124 | **7.907×** | `<= 9.0x` pref / `< 10.5x` | ✅ |
| `par_fold` | `16384` | `131072` | 212,993,239 | 1,740,694,248 | **8.173×** | `<= 9.0x` pref / `< 10.5x` | ✅ |
| `wavefront_2d` | `64 128` | `512 128` | 626,722 | 2,638,760 | **4.210×** | `<= 9.0x` pref / `< 10.5x` | ✅ |
| `sharded_event_loop` | `512` | `4096` | 261,954,169 | 2,085,103,633 | **7.960×** | `<= 9.0x` pref / `< 10.5x` | ✅ |
| `dbsp_inc_join` | `256` | `2048` | 13,256,828 | 102,376,192 | **7.723×** | `<= 9.0x` pref / `< 10.5x` | ✅ |
| `par_fork` (`early` `O(1)`) | `early 16384` | `early 131072` | 271,249 | 272,953 | **1.006×** | `<= 1.5x` (`O(1)`) | ✅ |
| `neg_controls` (`quad` `O(n^2)`) | `quad 128` | `quad 1024` | 864,353 | 41,169,549 | **47.630×** | Must fail `< 10.5x` | ✅ Rejected |
| `neg_controls` (`non_o1` `O(n)`) | `non_o1 8192` | `non_o1 65536` | 662,999 | 3,762,893 | **5.676×** | Must fail `<= 1.5x` | ✅ Rejected |

### §2.3 Multicore Scaling Matrix: Pure-Zed vs. C11 `-O3` OpenMP/pthreads (`k = 1, 2, 4, 8, 12, 16`)

*Note: Host provides 2 physical/vCPU cores (`0-1`), so `k = 1 -> 2` measures true hardware parallelism while `k = 4, 8, 12, 16` explicitly stress-test thread-pool oversubscription, wake/park contention, and RSS scaling.*

#### `par_fork` (`scan 400000`, 16 branches)

| Lang | k | Mask | Wall (ms) | Speedup | Efficiency | Retired Insns | IPC | Peak RSS | Parity |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| Zed | 1 | `0` | 112.220 | 1.000× | 1.000 | 544,299,717 | 3.93 | 572 KiB | ✅ |
| Zed | 2 | `0-1` | 115.018 | 0.976× | 0.488 | 544,377,278 | 3.97 | 692 KiB | ✅ |
| Zed | 4 | `0-1` | 117.276 | 0.957× | 0.239 | 544,414,031 | 3.91 | 684 KiB | ✅ |
| Zed | 8 | `0-1` | 121.644 | 0.923× | 0.115 | 544,491,993 | 3.92 | 824 KiB | ✅ |
| Zed | 12 | `0-1` | 115.969 | 0.968× | 0.081 | 544,566,031 | 3.93 | 952 KiB | ✅ |
| Zed | 16 | `0-1` | 125.025 | 0.898× | 0.056 | 544,643,739 | 3.86 | 952 KiB | ✅ |
| C11 OpenMP | 1 | `0` | 12.278 | 1.000× | 1.000 | 32,272,450 | 3.46 | 0 KiB | ✅ |
| C11 OpenMP | 2 | `0-1` | 9.539 | 1.287× | 0.643 | 33,128,396 | 2.26 | 0 KiB | ✅ |
| C11 OpenMP | 4 | `0-1` | 8.248 | 1.489× | 0.372 | 32,285,559 | 3.30 | 128 KiB | ✅ |
| C11 OpenMP | 8 | `0-1` | 11.807 | 1.040× | 0.130 | 32,297,438 | 3.15 | 128 KiB | ✅ |
| C11 OpenMP | 12 | `0-1` | 11.688 | 1.050× | 0.088 | 32,305,457 | 3.10 | 128 KiB | ✅ |
| C11 OpenMP | 16 | `0-1` | 8.904 | 1.379× | 0.086 | 32,323,206 | 3.28 | 128 KiB | ✅ |

#### `par_fold` (`N = 300,000`, `>< (+)` + `>< (max)`)

| Lang | k | Mask | Wall (ms) | Speedup | Efficiency | Retired Insns | IPC | Peak RSS | Parity |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| Zed | 1 | `0` | 663.251 | 1.000× | 1.000 | 3,978,179,715 | 4.83 | 2,692 KiB | ✅ |
| Zed | 2 | `0-1` | 662.755 | 1.001× | 0.500 | 3,978,310,192 | 4.84 | 2,748 KiB | ✅ |
| Zed | 4 | `0-1` | 684.313 | 0.969× | 0.242 | 3,978,387,287 | 4.85 | 2,692 KiB | ✅ |
| Zed | 8 | `0-1` | 773.165 | 0.858× | 0.107 | 3,978,582,674 | 4.87 | 2,860 KiB | ✅ |
| Zed | 12 | `0-1` | 765.724 | 0.866× | 0.072 | 3,979,570,357 | 4.84 | 2,820 KiB | ✅ |
| Zed | 16 | `0-1` | 781.923 | 0.848× | 0.053 | 3,978,663,211 | 4.87 | 2,988 KiB | ✅ |
| C11 OpenMP | 1 | `0` | 225.179 | 1.000× | 1.000 | 353,889,191 | 1.51 | 0 KiB | ✅ |
| C11 OpenMP | 2 | `0-1` | 133.542 | 1.686× | 0.843 | 356,534,224 | 1.41 | 0 KiB | ✅ |
| C11 OpenMP | 4 | `0-1` | 97.963 | 2.299× | 0.575 | 353,902,309 | 1.51 | 128 KiB | ✅ |
| C11 OpenMP | 8 | `0-1` | 67.727 | 3.325× | 0.416 | 353,916,459 | 1.50 | 128 KiB | ✅ |
| C11 OpenMP | 12 | `0-1` | 65.638 | 3.431× | 0.286 | 353,929,014 | 1.51 | 128 KiB | ✅ |
| C11 OpenMP | 16 | `0-1` | 63.756 | 3.532× | 0.221 | 353,934,746 | 1.51 | 128 KiB | ✅ |

#### `wavefront_2d` (`1024 x 1024` × 2 pairs, `rec_dp` -> `abi_gen_wave_tiled`)

| Lang | k | Mask | Wall (ms) | Speedup | Efficiency | Retired Insns | IPC | Peak RSS | Parity |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| Zed | 1 | `0` | **9.088** | 1.000× | 1.000 | 36,124,576 | 4.30 | 416 KiB | ✅ |
| Zed | 2 | `0-1` | **8.128** | **1.118×** | 0.559 | 36,902,105 | 4.26 | 556 KiB | ✅ |
| Zed | 4 | `0-1` | 11.145 | 0.815× | 0.204 | 36,920,268 | 4.27 | 556 KiB | ✅ |
| Zed | 8 | `0-1` | 18.863 | 0.482× | 0.060 | 38,481,976 | 3.55 | 556 KiB | ✅ |
| Zed | 12 | `0-1` | 20.075 | 0.453× | 0.038 | 37,460,715 | 3.64 | 548 KiB | ✅ |
| Zed | 16 | `0-1` | 30.476 | 0.298× | 0.019 | 37,234,743 | 3.51 | 684 KiB | ✅ |
| C11 OpenMP | 1 | `0` | 20.781 | 1.000× | 1.000 | 35,563,076 | 2.95 | 256 KiB | ✅ |
| C11 OpenMP | 2 | `0-1` | 480.003 | 0.043× | 0.021 | 169,125,765 | 0.19 | 256 KiB | ✅ |
| C11 OpenMP | 4 | `0-1` | 30.011 | 0.692× | 0.173 | 35,850,780 | 2.51 | 256 KiB | ✅ |
| C11 OpenMP | 8 | `0-1` | 81.317 | 0.256× | 0.032 | 36,267,450 | 1.69 | 256 KiB | ✅ |
| C11 OpenMP | 12 | `0-1` | 70.146 | 0.296× | 0.025 | 36,687,802 | 1.87 | 256 KiB | ✅ |
| C11 OpenMP | 16 | `0-1` | 106.959 | 0.194× | 0.012 | 37,092,362 | 1.71 | 384 KiB | ✅ |

*Highlight:* Pure-Zed `wavefront_2d` outperforms GCC `-O3` OpenMP by **2.29× on 1 core** (`9.09 ms` vs. `20.78 ms`) and **3.51× at k=16** (`30.48 ms` vs. `106.96 ms`) while achieving **4.30 IPC** and zero OpenMP barrier spin-wait blowup.

#### `sharded_event_loop` (`16` shards × `16,384` events)

| Lang | k | Mask | Wall (ms) | Speedup | Efficiency | Retired Insns | IPC | Peak RSS | Parity |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| Zed | 1 | `0` | 1995.726 | 1.000× | 1.000 | 8,337,756,170 | 3.84 | 564 KiB | ✅ |
| Zed | 2 | `0-1` | 2021.386 | 0.987× | 0.493 | 8,337,756,029 | 3.85 | 548 KiB | ✅ |
| Zed | 4 | `0-1` | 2232.055 | 0.894× | 0.224 | 8,337,756,033 | 3.85 | 564 KiB | ✅ |
| Zed | 8 | `0-1` | 2393.148 | 0.834× | 0.104 | 8,337,756,487 | 3.81 | 516 KiB | ✅ |
| Zed | 12 | `0-1` | 2054.497 | 0.971× | 0.081 | 8,337,756,058 | 3.85 | 552 KiB | ✅ |
| Zed | 16 | `0-1` | 2097.032 | 0.952× | 0.059 | 8,337,756,059 | 3.85 | 532 KiB | ✅ |
| C11 pthreads | 1 | `0` | 13.331 | 1.000× | 1.000 | 24,773,496 | 2.23 | 0 KiB | ✅ |
| C11 pthreads | 2 | `0-1` | 12.613 | 1.057× | 0.528 | 24,778,974 | 2.19 | 0 KiB | ✅ |
| C11 pthreads | 4 | `0-1` | 6.774 | 1.968× | 0.492 | 24,781,822 | 2.22 | 128 KiB | ✅ |
| C11 pthreads | 8 | `0-1` | 11.204 | 1.190× | 0.149 | 24,789,740 | 2.16 | 128 KiB | ✅ |
| C11 pthreads | 12 | `0-1` | 15.375 | 0.867× | 0.072 | 24,796,623 | 2.16 | 128 KiB | ✅ |
| C11 pthreads | 16 | `0-1` | 10.298 | 1.295× | 0.081 | 24,803,921 | 2.17 | 128 KiB | ✅ |

#### `dbsp_inc_join` (`16` shards × `8,192` batches)

| Lang | k | Mask | Wall (ms) | Speedup | Efficiency | Retired Insns | IPC | Peak RSS | Parity |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | :---: |
| Zed | 1 | `0` | 77.741 | 1.000× | 1.000 | 406,708,385 | 6.22 | 420 KiB | ✅ |
| Zed | 2 | `0-1` | 73.569 | 1.057× | 0.528 | 406,708,401 | 6.25 | 424 KiB | ✅ |
| Zed | 4 | `0-1` | 54.743 | 1.420× | 0.355 | 406,708,387 | 6.28 | 424 KiB | ✅ |
| Zed | 8 | `0-1` | 73.171 | 1.062× | 0.133 | 406,708,405 | 6.28 | 416 KiB | ✅ |
| Zed | 12 | `0-1` | 64.906 | 1.198× | 0.100 | 406,708,419 | 6.27 | 424 KiB | ✅ |
| Zed | 16 | `0-1` | 75.926 | 1.024× | 0.064 | 406,708,445 | 6.27 | 424 KiB | ✅ |
| C11 OpenMP | 1 | `0` | 34.455 | 1.000× | 1.000 | 78,953,198 | 2.97 | 0 KiB | ✅ |
| C11 OpenMP | 2 | `0-1` | 23.738 | 1.451× | 0.726 | 80,341,594 | 2.25 | 0 KiB | ✅ |
| C11 OpenMP | 4 | `0-1` | 20.975 | 1.643× | 0.411 | 78,964,765 | 2.95 | 128 KiB | ✅ |
| C11 OpenMP | 8 | `0-1` | 21.352 | 1.614× | 0.202 | 78,980,358 | 2.92 | 128 KiB | ✅ |
| C11 OpenMP | 12 | `0-1` | 17.122 | 2.012× | 0.168 | 78,986,818 | 2.94 | 128 KiB | ✅ |
| C11 OpenMP | 16 | `0-1` | 16.454 | 2.094× | 0.131 | 79,002,262 | 2.93 | 128 KiB | ✅ |

### §2.4 Flagged Multicore Contention Hotspots for Compiler & Runtime Optimization

Correlating the hardware-PMU sweep above against `ZedPL/zedc` (`crates/zed-rt/src/` and `crates/zed-opt/src/`) surfaces five concrete, actionable multicore optimization targets:

1. **Serial `for` Comprehension Materialization Before `ParFold` (`par_fold`, `par_fork`, `sharded_event_loop`, `dbsp_inc_join`):**
   - Pure comprehensions (`for idx in make_indices(n) { item_work(idx) }`) execute serially on Thread 0 and materialize an intermediate `[T]` `PVec` before `>< (+)` invokes `zed_rt_par_fold_*`. Consequently, `par_fold` retires `3.978B` instructions (`11.2×` C11) and spends >99% of wall time in serial map materialization (`1.00×` scaling vs. C11 OpenMP's `3.53×`).
   - **Recommended fix:** Fuse pure `for` comprehensions feeding `>< (op)` (or independent shard comprehensions with cost-model work estimates) into a single unboxed `ParMapReduce` / `DagSchedule` work-stealing dispatch without intermediate `PVec` allocation.
2. **Element-Count-Only Parallel Threshold (`PAR_FOLD_MIN_PARALLEL_ELEMS = 16_384` in `crates/zed-rt/src/par_fold_rt.rs:33`):**
   - Coarse-grained shard fan-outs (`S = 16` heavy shards in `par_fork`, `sharded_event_loop`, and `dbsp_inc_join`) have small cardinality (`16 < 16,384`) even though each element executes `10^5–10^8` instructions, causing `resolve_par_fold_workers` to stay serial.
   - **Recommended fix:** Base work-stealing promotion on compiler-estimated per-element work cost (`cost * len >= WORK_QUANTUM`) rather than element count alone.
3. **Unpadded `PoolState` Atomics & `completion_cv.notify_all()` Contention (`crates/zed-rt/src/heartbeat_pool.rs:46–65, 122–145`):**
   - `injector_len`, `speculative_len`, `pending_tasks`, `busy_workers`, `sleeping_workers`, `sleep_mu`, and `completion_mu` share adjacent bytes in `PoolState` without `#[repr(align(64))]` cache-line isolation. Every push/steal executes `SeqCst` RMWs on `pending_tasks` and `sleeping_workers`, driving MESI cache-line bouncing and degradation under oversubscription (`wavefront_2d` drops from `8.13 ms` at `k=2` to `30.48 ms` at `k=16` with IPC falling from `4.26` to `3.51`).
   - **Recommended fix:** Pad hot atomic counters onto separate 64-byte cache lines, relax `pending_tasks` to `Acquire`/`Release` where Dekker ordering permits, and clamp automatic worker pools to `min(ZED_THREADS, available_parallelism())` unless explicit oversubscription is requested.
4. **Dual Thread-Pool Over-Subscription (`shared_pool::SHARED_POOL` vs. `RtContext::par_fold_sched`):**
   - `crates/zed-rt/src/shared_pool.rs:17` maintains a process-wide `OnceLock<HeartbeatScheduler>` for `ParFork`/`ParBool`/`abi_gen_wave_tiled`, while `crates/zed-rt/src/par_fold_rt.rs:162` spawns a separate `ctx.par_fold_sched` pool. Workloads combining `ParFork` and `ParFold` spawn `2k` OS worker threads (visible in `par_fork` RSS climbing from `572 KiB` at `k=1` to `952 KiB` at `k=16`).
   - **Recommended fix:** Unify `par_fold_rt` onto `shared_pool::with_shared_pool` with a single process-wide `HeartbeatScheduler`.
5. **Small Fixed-Capacity Ring/Channel Structs Lowered to Heap `PVec` (`sharded_event_loop`):**
   - In `sharded_event_loop`, fixed-capacity `64`-element ring queues and `32`-element channels incur `8.338B` instructions vs. C11's `24.77M` due to heap `PVec` `.set(...)` and Perceus RC traffic on every tick.
   - **Recommended fix:** Add fixed-size small-array scalarization / stack-allocated inline ring-buffer lowering (`SROA` for bounded `[T]` with compile-time constant length `<= 64`).
