# ZedPL Language Coverage Suite (`benchmarks/lang_suite`)

Self-contained cross-language benchmarks pairing idiomatic pure-Zed implementations against clean, idiomatic **naive C11** baselines (`gcc -O3 -march=native -std=c11`). Every benchmark verifies bit-identical canonical outputs (`Zed JIT == Pre-PE AOT == Post-PE Stripped AOT ELF == C11`), standalone stripped AOT ELF size (`< 1 MB`, `0` compiler symbols, `0` RPATHs, `ZED_RT_ASSERT_UNIQUE=1`), and Core-0 Hardware-PMU `1x -> 8x` linear scaling (`zedc bench --require-pmu`).

![ZedPL Language Coverage Suite Shootout](../../charts/lang_suite_shootout.svg)

## Benchmarks (Core-0 Hardware PMU, 5-Run Median)

| Benchmark | Language Features Exercised | Default `N` | Canonical Output | Zed Stripped ELF | Zed AOT (ms) | Naive C11 `-O3` (ms) | Wall (Zed/C11) | PMU Inst (Zed/C11) | PMU Cyc (Zed/C11) | Core-0 PMU `1x -> 8x` |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `dbsp_graph_delta` | Incremental DBSP Z-set graph delta query, `#ins \| #del` atoms, total sign map, in-place updates | 16,384 | `50173580` | 235,808 B | 6.003 | 8.219 | **0.73x** | 8.55x | 3.14x | 7.31x (`preferred`) |
| `adt_expr_eval` | ADTs (`#const \| #var \| ...`), exhaustive `match`, total singleton-key constant map, `#divByZero` | 4,096 | `1834075407` | 260,384 B | 4.469 | 2.914 | 1.53x | 22.21x | 5.93x | 8.79x (`preferred`) |
| `grammar_log_parse` | `struct ... grammar` big/little-endian binary `serializeBytes`/`parseBytes`, `#syntaxError`, total map | 4,096 | `443623` | 276,768 B | 10.756 | 3.996 | 2.69x | 71.88x | 14.82x | 7.98x (`preferred`) |
| `exact_bigint_rat` | Built-in arbitrary-precision `BigInt` (`int`) 2x2 continued-fraction matrices + exact `rat` | 1,024 | `534479510` | 215,328 B | 87.907 | 25.873 | 3.40x | 6.48x | 4.20x | 8.00x (`preferred`) |
| `hurwitz_ad_grad` | Built-in Hurwitz `quat4` (`alg_mul`, `conj`, `normSq`) + built-in reverse-mode AD `grad` | 8,192 | `650361650` | 268,576 B | 56.077 | 2.949 | 19.02x | 219.77x | 52.25x | 7.96x (`preferred`) |
| `closure_pipeline` | Higher-order closures (`make_affine`), `.where`, `.whereMap`, `.fold` | 16,384 | `299527` | 256,288 B | 108.913 | 4.527 | 24.06x | 130.80x | 76.70x | 9.23x (`hard-cap`) |

Machine-readable baseline measurements are recorded in [`baseline.json`](baseline.json).

## Running & Verifying

For each benchmark `<name>` in `benchmarks/lang_suite/<name>/`:

```bash
# Format & typecheck (0 errors, 0 warnings)
zedc fmt --check benchmarks/lang_suite/<name>/<name>.zed
zedc check --deny-warnings --dot-assign benchmarks/lang_suite/<name>/<name>.zed

# Build stripped AOT ELF (< 1 MB) & audit
zedc build --strip --no-dwarf --opt release --dot-assign -o /tmp/zed_<name> benchmarks/lang_suite/<name>/<name>.zed
zedc check-exe /tmp/zed_<name> benchmarks/lang_suite/<name>/<name>.zed

# Build naive C11 baseline & verify bit-identical parity
gcc -O3 -march=native -std=c11 -Wall -Wextra -Werror benchmarks/lang_suite/<name>/<name>.c -o /tmp/c_<name> -lm
diff -u <(ZED_RT_ASSERT_UNIQUE=1 /tmp/zed_<name> | sed 's/^int://') <(/tmp/c_<name>)

# Core-0 Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 zedc bench --require-pmu --dot-assign benchmarks/lang_suite/<name>/<name>.zed

# Regenerate pure-Zed SVG shootout chart
zedc run --opt release --dot-assign benchmarks/lang_suite/chart_svg.zed > charts/lang_suite_shootout.svg
```
