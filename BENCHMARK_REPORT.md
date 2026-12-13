# zed-benchmarks Report (`mode=bench`)

- **Timestamp (UTC):** `2026-12-12T03:32:45.897900+00:00`
- **Host:** `Linux-7.3.6-300.fc45.x86_64-x86_64-with-glibc2.44` (`x86_64`, `32` CPUs)
- **Samples:** `5` cold, `5` warm-JIT iters
- **Pinned cores:** `0`

## Toolchains

| Language | Version |
| --- | --- |
| `c` | `gcc (GCC) 16.2.1 20261029 (Red Hat 16.2.1-3)` |
| `cpp` | `g++ (GCC) 16.2.1 20261029 (Red Hat 16.2.1-3)` |
| `rust` | `rustc 1.102.0-nightly (59cbdee2e 2026-11-17)` |
| `go` | `go version go1.27.4-X:nodwarf5 linux/amd64` |
| `java` | `java version "27.0.1.1" 2026-11-17` |
| `julia` | `julia version 1.13.3` |
| `python` | `Python 3.15.2` |
| `zed` | `zedc 0.1.0` |

## Summary Comparison (Zed vs. GCC -O3 C)

| Benchmark | Zed Wall (Median) | C Wall (Median) | Zed / C Wall | Python / Zed Speedup | Zed / C Insns | Peak RSS (Zed vs C) | Zed Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `nbody` | 633.49 ms | 215.16 ms | **2.94×** | **38.73×** | 3.65× | 2,204 KiB (2,216 C) | 516.4 KiB (528,840 B) |
| `spectral_norm` | 756.28 ms | 100.20 ms | **7.55×** | **20.19×** | 18.04× | 2,432 KiB (2,204 C) | 526.0 KiB (538,640 B) |
| `binary_trees` | 6801.01 ms | 1103.65 ms | **6.16×** | **0.83×** | 4.40× | 34,744 KiB (35,268 C) | 483.0 KiB (494,552 B) |
| `mandelbrot` | 1068.56 ms | 709.21 ms | **1.51×** | **36.21×** | 2.74× | 1,940 KiB (2,220 C) | 484.1 KiB (495,760 B) |
| `fannkuch_redux` | 1856.80 ms | 1982.83 ms | **0.94×** | **27.48×** | 1.03× | 1,888 KiB (2,280 C) | 559.7 KiB (573,168 B) |
| `word_freq_hash` | 344.90 ms | 18.28 ms | **18.87×** | **1.25×** | 23.59× | 12,488 KiB (6,812 C) | 548.5 KiB (561,640 B) |
| `json_escape_scan` | 524.12 ms | 163.22 ms | **3.21×** | **12.15×** | 5.56× | 2,456 KiB (2,392 C) | 568.0 KiB (581,608 B) |
| `graph_dijkstra` | 394.72 ms | 17.26 ms | **22.87×** | **0.83×** | 78.27× | 11,436 KiB (6,800 C) | 516.2 KiB (528,552 B) |
| **Geometric mean** | — | — | **4.77×** | **7.31×** | **7.33×** | — | **525.2 KiB** (mean) |

### Cross-Language Overview Charts (Seaborn)

![Cross-language overview relative to GCC -O3 C](charts/overview_vs_c.png)

![Standalone stripped native binary sizes](charts/binary_size.png)

## `nbody` (`N = 5,000,000`, domain `numeric-fp64`)

- **Verified stdout SHA-256:** `a209785651d3f855b56ffcac6bce1eda49dff67124f34418aedd4ddb91c384c8`

![nbody cross-language comparison](charts/nbody.png)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `c` | 215.16 ms (IQR 7.36) | — | 1,975,170,598 | 1,014,429,667 | 7,839 | 2,216 KiB | 10.6 KiB (10,896 B) |
| `cpp` | 213.42 ms (IQR 4.40) | — | 1,977,734,619 | 1,015,751,181 | 22,656 | 4,252 KiB | 10.6 KiB (10,896 B) |
| `rust` | 192.60 ms (IQR 2.15) | — | 1,680,303,944 | 914,834,123 | 9,238 | 1,988 KiB | 310.8 KiB (318,280 B) |
| `go` | 267.50 ms (IQR 1.59) | — | 3,535,480,531 | 1,272,724,715 | 19,440 | 1,880 KiB | 1496.0 KiB (1,531,928 B) |
| `java` | 339.97 ms (IQR 6.73) | 249.06 ms (IQR 6.53) | 3,824,965,125 | 1,503,395,644 | 5,383,388 | 46,716 KiB | — |
| `julia` | 648.19 ms (IQR 133.06) | 241.96 ms (IQR 0.27) | 5,025,562,797 | 2,670,628,115 | 28,155,929 | 239,908 KiB | — |
| `python` | 24532.28 ms (IQR 915.93) | — | 325,505,966,281 | 112,006,090,354 | 2,586,764 | 10,860 KiB | — |
| `zed` | 633.49 ms (IQR 24.62) | — | 7,201,201,514 | 3,319,957,075 | 52,423 | 2,204 KiB | 516.4 KiB (528,840 B) |

## `spectral_norm` (`N = 2,000`, domain `linear-algebra-cache`)

- **Verified stdout SHA-256:** `a1c719a1eb113f34314469d275635aa2dbdc6aa02020cd8a6aa4503813e8528f`

![spectral_norm cross-language comparison](charts/spectral_norm.png)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `c` | 100.20 ms (IQR 1.35) | — | 636,424,434 | 477,613,912 | 36,216 | 2,204 KiB | 14.7 KiB (15,064 B) |
| `cpp` | 100.84 ms (IQR 1.83) | — | 623,892,375 | 478,602,364 | 19,533 | 4,248 KiB | 14.8 KiB (15,128 B) |
| `rust` | 119.34 ms (IQR 0.47) | — | 1,401,995,103 | 568,397,435 | 11,770 | 1,988 KiB | 310.7 KiB (318,128 B) |
| `go` | 154.73 ms (IQR 0.79) | — | 3,121,419,115 | 728,833,246 | 29,438 | 1,944 KiB | 1496.0 KiB (1,531,928 B) |
| `java` | 257.75 ms (IQR 5.50) | 151.91 ms (IQR 0.85) | 2,908,766,473 | 1,118,454,124 | 5,878,733 | 45,660 KiB | — |
| `julia` | 518.72 ms (IQR 16.14) | 152.29 ms (IQR 0.55) | 3,520,532,142 | 2,113,022,408 | 25,354,867 | 234,960 KiB | — |
| `python` | 15269.27 ms (IQR 847.89) | — | 265,226,787,529 | 71,371,464,062 | 9,014,991 | 10,796 KiB | — |
| `zed` | 756.28 ms (IQR 2.24) | — | 11,483,799,582 | 3,564,353,367 | 181,088 | 2,432 KiB | 526.0 KiB (538,640 B) |

## `binary_trees` (`N = 18`, domain `memory-allocation-trees`)

- **Verified stdout SHA-256:** `a30935fe7dfa41e5b51d1774c123b9a242a0dea7c96291c41f8539d5c3d03b75`

![binary_trees cross-language comparison](charts/binary_trees.png)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `c` | 1103.65 ms (IQR 10.53) | — | 21,657,997,406 | 5,055,210,592 | 2,374,573 | 35,268 KiB | 14.7 KiB (15,016 B) |
| `cpp` | 1268.08 ms (IQR 16.01) | — | 23,139,365,824 | 5,976,705,982 | 2,307,152 | 36,736 KiB | 22.8 KiB (23,304 B) |
| `rust` | 1650.46 ms (IQR 91.95) | — | 25,780,920,052 | 5,984,562,085 | 28,154,656 | 34,712 KiB | 288.3 KiB (295,184 B) |
| `go` | 1857.06 ms (IQR 64.65) | — | 30,779,780,285 | 8,512,103,491 | 24,684,882 | 49,588 KiB | 1496.0 KiB (1,531,928 B) |
| `java` | 401.04 ms (IQR 8.41) | 177.92 ms (IQR 3.31) | 4,901,321,808 | 1,316,186,338 | 3,321,150 | 275,644 KiB | — |
| `julia` | 740.65 ms (IQR 73.95) | 484.56 ms (IQR 17.23) | 8,980,894,628 | 2,983,869,357 | 16,729,721 | 263,660 KiB | — |
| `python` | 5656.91 ms (IQR 187.11) | — | 84,622,971,429 | 25,689,325,373 | 69,846,546 | 43,200 KiB | — |
| `zed` | 6801.01 ms (IQR 72.04) | — | 95,327,222,963 | 31,598,549,042 | 20,560,230 | 34,744 KiB | 483.0 KiB (494,552 B) |

## `mandelbrot` (`N = 4,000`, domain `branching-simd-bitpack`)

- **Verified stdout SHA-256:** `5038cb36cec9240c2454532489da01eb626a2979d02faf4e53eaf841a2ac5ee0`

![mandelbrot cross-language comparison](charts/mandelbrot.png)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `c` | 709.21 ms (IQR 3.55) | — | 5,033,168,682 | 3,457,550,885 | 8,520 | 2,220 KiB | 10.7 KiB (10,936 B) |
| `cpp` | 712.63 ms (IQR 3.21) | — | 5,035,732,579 | 3,458,261,235 | 21,956 | 3,916 KiB | 10.7 KiB (10,936 B) |
| `rust` | 735.00 ms (IQR 6.92) | — | 5,496,095,432 | 3,571,577,689 | 9,835 | 2,196 KiB | 286.9 KiB (293,784 B) |
| `go` | 751.69 ms (IQR 6.14) | — | 9,120,116,894 | 3,625,803,400 | 31,505 | 1,944 KiB | 1496.0 KiB (1,531,928 B) |
| `java` | 807.89 ms (IQR 28.32) | 711.77 ms (IQR 5.69) | 6,050,305,959 | 3,899,465,718 | 5,084,909 | 46,460 KiB | — |
| `julia` | 1456.66 ms (IQR 16.65) | 713.49 ms (IQR 5.49) | 10,998,284,663 | 6,576,628,665 | 59,577,971 | 274,080 KiB | — |
| `python` | 38687.86 ms (IQR 1147.31) | — | 578,614,455,166 | 180,903,386,333 | 7,312,090 | 10,600 KiB | — |
| `zed` | 1068.56 ms (IQR 1.39) | — | 13,766,724,317 | 5,122,379,153 | 12,008 | 1,940 KiB | 484.1 KiB (495,760 B) |

## `fannkuch_redux` (`N = 11`, domain `combinatorics-branching`)

- **Verified stdout SHA-256:** `496853c07b61c35473bd742f66bbcf51dc054288614ab62f1529fc07703ebdb5`

![fannkuch_redux cross-language comparison](charts/fannkuch_redux.png)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `c` | 1982.83 ms (IQR 14.02) | — | 14,686,599,396 | 9,318,149,425 | 24,047 | 2,280 KiB | 10.7 KiB (10,912 B) |
| `cpp` | 1955.24 ms (IQR 29.48) | — | 14,729,078,327 | 9,247,896,085 | 44,236 | 3,916 KiB | 10.7 KiB (10,912 B) |
| `rust` | 1762.39 ms (IQR 28.46) | — | 16,136,943,982 | 8,259,672,625 | 12,143 | 1,956 KiB | 287.4 KiB (294,320 B) |
| `go` | 1714.81 ms (IQR 44.47) | — | 20,490,374,994 | 7,986,794,513 | 54,274 | 1,880 KiB | 1496.0 KiB (1,531,928 B) |
| `java` | 2232.63 ms (IQR 6.81) | 1921.66 ms (IQR 53.47) | 32,507,308,353 | 10,343,079,968 | 5,617,771 | 46,636 KiB | — |
| `julia` | 2027.12 ms (IQR 18.23) | 1802.76 ms (IQR 13.34) | 18,940,077,919 | 9,452,384,111 | 12,682,212 | 211,220 KiB | — |
| `python` | 51018.50 ms (IQR 1237.76) | — | 794,133,531,141 | 234,616,484,164 | 6,192,040 | 10,284 KiB | — |
| `zed` | 1856.80 ms (IQR 48.52) | — | 15,137,618,265 | 8,950,970,234 | 31,800 | 1,888 KiB | 559.7 KiB (573,168 B) |

## `word_freq_hash` (`N = 500,000`, domain `hashing-text-sort`)

- **Verified stdout SHA-256:** `7d0551b0a0862e749f47429a292403d0c1c7be2d0b0730cce8367113a4c2cbe4`

![word_freq_hash cross-language comparison](charts/word_freq_hash.png)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `c` | 18.28 ms (IQR 0.65) | — | 205,063,569 | 70,107,188 | 68,251 | 6,812 KiB | 10.7 KiB (10,960 B) |
| `cpp` | 29.22 ms (IQR 1.56) | — | 299,172,273 | 114,894,194 | 120,122 | 8,340 KiB | 38.9 KiB (39,800 B) |
| `rust` | 30.80 ms (IQR 1.35) | — | 335,304,705 | 136,806,433 | 156,454 | 6,860 KiB | 310.7 KiB (318,192 B) |
| `go` | 34.48 ms (IQR 2.88) | — | 380,869,330 | 129,138,052 | 164,352 | 10,860 KiB | 1516.0 KiB (1,552,408 B) |
| `java` | 165.65 ms (IQR 10.94) | 45.23 ms (IQR 7.36) | 1,361,237,097 | 604,276,630 | 5,700,853 | 83,376 KiB | — |
| `julia` | 460.67 ms (IQR 30.32) | 37.59 ms (IQR 1.48) | 2,787,635,077 | 1,759,235,996 | 32,020,566 | 271,472 KiB | — |
| `python` | 431.87 ms (IQR 10.07) | — | 5,241,316,982 | 1,777,089,456 | 2,434,319 | 101,732 KiB | — |
| `zed` | 344.90 ms (IQR 2.12) | — | 4,836,455,008 | 1,591,757,248 | 1,480,305 | 12,488 KiB | 548.5 KiB (561,640 B) |

## `json_escape_scan` (`N = 1,000,000`, domain `parsing-switch-lut`)

- **Verified stdout SHA-256:** `acb35f3cd1cd6e32546909f2af5056390deedc619b47e7f62e16aad847436f6b`

![json_escape_scan cross-language comparison](charts/json_escape_scan.png)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `c` | 163.22 ms (IQR 15.32) | — | 1,501,256,479 | 799,356,946 | 2,062,923 | 2,392 KiB | 10.7 KiB (10,960 B) |
| `cpp` | 161.09 ms (IQR 35.00) | — | 1,525,272,013 | 811,944,315 | 2,319,736 | 4,552 KiB | 18.8 KiB (19,248 B) |
| `rust` | 225.56 ms (IQR 59.78) | — | 2,068,718,471 | 1,030,042,735 | 1,731,303 | 2,208 KiB | 291.5 KiB (298,536 B) |
| `go` | 325.25 ms (IQR 37.59) | — | 4,204,209,771 | 1,551,134,951 | 2,080,952 | 2,136 KiB | 1496.0 KiB (1,531,928 B) |
| `java` | 342.29 ms (IQR 16.72) | 251.35 ms (IQR 1.53) | 3,394,608,088 | 1,473,908,891 | 7,215,271 | 47,544 KiB | — |
| `julia` | 1040.44 ms (IQR 19.84) | 222.43 ms (IQR 1.25) | 8,614,317,769 | 4,732,665,061 | 68,172,364 | 279,748 KiB | — |
| `python` | 6366.26 ms (IQR 96.94) | — | 104,699,258,535 | 29,890,842,573 | 4,099,903 | 11,112 KiB | — |
| `zed` | 524.12 ms (IQR 30.38) | — | 8,346,154,829 | 2,468,295,124 | 736,833 | 2,456 KiB | 568.0 KiB (581,608 B) |

## `graph_dijkstra` (`N = 100,000`, domain `graphs-priority-queue`)

- **Verified stdout SHA-256:** `1422c30aaa34ec6f65658e56e812164f9445a1ec4b665118c2b725b9d26466a4`

![graph_dijkstra cross-language comparison](charts/graph_dijkstra.png)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `c` | 17.26 ms (IQR 0.46) | — | 69,229,423 | 69,413,859 | 1,017,216 | 6,800 KiB | 10.7 KiB (10,968 B) |
| `cpp` | 19.99 ms (IQR 4.40) | — | 75,263,270 | 74,380,156 | 1,062,687 | 9,012 KiB | 10.8 KiB (11,032 B) |
| `rust` | 22.31 ms (IQR 1.52) | — | 73,447,687 | 83,625,287 | 1,073,274 | 9,900 KiB | 291.1 KiB (298,040 B) |
| `go` | 19.89 ms (IQR 2.00) | — | 106,010,259 | 86,598,287 | 1,312,052 | 7,064 KiB | 1496.0 KiB (1,531,928 B) |
| `java` | 131.05 ms (IQR 16.67) | 12.66 ms (IQR 0.14) | 582,104,440 | 398,927,737 | 6,879,489 | 51,960 KiB | — |
| `julia` | 780.85 ms (IQR 6.87) | 14.13 ms (IQR 0.75) | 5,465,724,248 | 3,371,296,746 | 59,820,511 | 278,184 KiB | — |
| `python` | 327.99 ms (IQR 54.96) | — | 3,218,726,071 | 1,426,518,036 | 10,037,040 | 38,032 KiB | — |
| `zed` | 394.72 ms (IQR 8.92) | — | 5,418,581,969 | 1,892,467,015 | 2,783,924 | 11,436 KiB | 516.2 KiB (528,552 B) |
