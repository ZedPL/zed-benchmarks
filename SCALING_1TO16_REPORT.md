# Zed 1-to-16 Core Scaling Report

- **CPU:** x86_64 Linux
- **Mode:** `bench` | **Timestamp:** `2027-01-02T01:09:14Z`
- **Core Sweep:** `1, 2, 4, 8, 12, 16`

## Speedup Matrix (vs 1 Core)

| Benchmark | 1c (ms) | 1c | 2c | 4c | 8c | 12c | 16c |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `nbody` | 376.36 | 1.00x | 0.99x | 0.97x | 0.95x | 0.98x | 0.96x |
| `spectral_norm` | 273.28 | 1.00x | 1.02x | 1.05x | 1.07x | 1.06x | 1.06x |
| `binary_trees` | 452.40 | 1.00x | 0.95x | 0.99x | 0.99x | 0.97x | 0.96x |
| `mandelbrot` | 2184.93 | 1.00x | 1.01x | 1.02x | 1.01x | 1.01x | 1.01x |
| `fannkuch_redux` | 4090.03 | 1.00x | 0.97x | 1.00x | 0.97x | 0.97x | 0.97x |
| `word_freq_hash` | 227.30 | 1.00x | 1.04x | 1.10x | 1.06x | 1.06x | 1.07x |
| `json_escape_scan` | 1691.33 | 1.00x | 1.01x | 1.01x | 1.02x | 1.00x | 0.97x |
| `graph_dijkstra` | 52.05 | 1.00x | 1.49x | 1.50x | 1.18x | 1.46x | 1.56x |
| `futamura_256` | 9302.94 | 1.00x | 1.00x | 1.00x | 0.99x | 0.99x | 0.99x |
| `xorfilter` | 289.21 | 1.00x | 1.00x | 0.94x | 0.91x | 0.85x | 0.95x |

## Scaling Curve (Mermaid)

```mermaid
xychart-beta
    title "Speedup vs Core Count"
    x-axis [1, 2, 4, 8, 12, 16]
    y-axis "Speedup (x)" 0 --> 16
    line "nbody" [1.00, 0.99, 0.97, 0.95, 0.98, 0.96]
    line "spectral_norm" [1.00, 1.02, 1.05, 1.07, 1.06, 1.06]
    line "binary_trees" [1.00, 0.95, 0.99, 0.99, 0.97, 0.96]
    line "mandelbrot" [1.00, 1.01, 1.02, 1.01, 1.01, 1.01]
    line "fannkuch_redux" [1.00, 0.97, 1.00, 0.97, 0.97, 0.97]
    line "word_freq_hash" [1.00, 1.04, 1.10, 1.06, 1.06, 1.07]
    line "json_escape_scan" [1.00, 1.01, 1.01, 1.02, 1.00, 0.97]
    line "graph_dijkstra" [1.00, 1.49, 1.50, 1.18, 1.46, 1.56]
    line "futamura_256" [1.00, 1.00, 1.00, 0.99, 0.99, 0.99]
    line "xorfilter" [1.00, 1.00, 0.94, 0.91, 0.85, 0.95]
```

## Parallel Efficiency at 16 Cores

```text
nbody                    [#...............................] 0.96x (6.0%)
spectral_norm            [##..............................] 1.06x (6.6%)
binary_trees             [#...............................] 0.96x (6.0%)
mandelbrot               [##..............................] 1.01x (6.3%)
fannkuch_redux           [#...............................] 0.97x (6.1%)
word_freq_hash           [##..............................] 1.07x (6.7%)
json_escape_scan         [#...............................] 0.97x (6.1%)
graph_dijkstra           [###.............................] 1.56x (9.7%)
futamura_256             [#...............................] 0.99x (6.2%)
xorfilter                [#...............................] 0.95x (5.9%)
```

