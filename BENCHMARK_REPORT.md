# Zed Cross-Language Benchmark Report

- **Mode:** `bench` | **Host:** AMD Ryzen 9 5950X 16-Core Processor | **Timestamp:** `2027-01-02T00:50:13Z`
- **Benchmarks:** `8` | **Languages:** `c, cpp, rust, go, java, julia, python, zed`

## Geometric-Mean Summary (Relative to Zed)

| Language | Shared | Geomean vs Zed |
| :--- | ---: | ---: |
| **c** | 8 | `0.35x` |
| **cpp** | 8 | `0.38x` |
| **rust** | 8 | `0.42x` |
| **go** | 8 | `0.48x` |
| **java** | 8 | `0.71x` |
| **julia** | 8 | `1.57x` |
| **python** | 8 | `12.24x` |
| **zed** | 8 | `1.00x` |

## Per-Benchmark Median Wall Time (ms), Build, RSS, ELF & SHA-256 Parity

| Benchmark | Zed (ms) | C (ms) | Zed/C | Build (ms) | RSS (KiB) | ELF (KiB) | SHA-256 | Parity |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :--- | :--- |
| `nbody` | 380.02 | 215.16 | `1.77x` | 222.38 | 3808 | 1993.2 | `a209785651d3` | **PASS** |
| `spectral_norm` | 257.87 | 100.20 | `2.57x` | 257.96 | 3792 | 2002.8 | `a1c719a1eb11` | **PASS** |
| `binary_trees` | 495.03 | 1103.65 | `0.45x` | 826.17 | 10436 | 3662.3 | `a30935fe7dfa` | **PASS** |
| `mandelbrot` | 2186.09 | 709.21 | `3.08x` | 263.56 | 3512 | 1992.5 | `5038cb36cec9` | **PASS** |
| `fannkuch_redux` | 4324.96 | 1982.83 | `2.18x` | 479.45 | 3268 | 2136.3 | `496853c07b61` | **PASS** |
| `word_freq_hash` | 226.37 | 18.28 | `12.38x` | 309.09 | 9848 | 1996.3 | `7d0551b0a086` | **PASS** |
| `json_escape_scan` | 1764.36 | 163.22 | `10.81x` | 936.97 | 3840 | 3676.3 | `acb35f3cd1cd` | **PASS** |
| `graph_dijkstra` | 40.89 | 17.26 | `2.37x` | 1024.13 | 7852 | 3679.7 | `1422c30aaa34` | **PASS** |
