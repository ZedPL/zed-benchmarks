# ZedPL Language Coverage Suite (`benchmarks/lang_suite`)

Self-contained cross-language benchmarks pairing idiomatic pure-Zed implementations against clean, idiomatic **naive C11** baselines (`gcc -O3 -march=native -std=c11`). Every benchmark verifies bit-identical canonical outputs (`Zed JIT == Pre-PE AOT == Post-PE Stripped AOT ELF == C11`), standalone stripped AOT ELF size (`< 1 MB`, `0` compiler symbols, `0` RPATHs, `ZED_RT_ASSERT_UNIQUE=1`), and Core-0 Hardware-PMU `1x -> 8x` linear scaling (`zedc bench --require-pmu`).

## Benchmarks

| Benchmark | Language Features Exercised | Default `N` | Canonical Output | Zed Stripped ELF | Zed AOT (ms) | Naive C11 `-O3` (ms) | Zed / C11 | Core-0 PMU `1x -> 8x` |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `adt_expr_eval` | ADTs (`#const \| #var \| ...`), exhaustive `match`, total singleton-key constant map, `#divByZero` | 4,096 | `1834075407` | 252,192 B | 4.987 | 2.991 | 1.67x | 8.128x (`preferred`) |
| `closure_pipeline` | Higher-order closures (`make_affine`), `.where`, `.whereMap`, `.fold` | 16,384 | `299527` | 260,384 B | 31.924 | 1.556 | 20.52x | 8.452x (`preferred`) |
| `grammar_log_parse` | `struct ... grammar` big/little-endian binary `serializeBytes`/`parseBytes`, `#syntaxError`, total map | 4,096 | `443623` | 276,768 B | 32.586 | 1.298 | 25.10x | 8.000x (`preferred`) |
| `exact_bigint_rat` | Built-in arbitrary-precision `BigInt` (`int`) 2x2 continued-fraction matrices + exact `rat` | 1,024 | `534479510` | 219,424 B | 31.974 | 7.589 | 4.21x | 7.999x (`preferred`) |
| `hurwitz_ad_grad` | Built-in Hurwitz `quat4` (`alg_mul`, `conj`, `normSq`) + built-in reverse-mode AD `grad` | 8,192 | `650361650` | 276,768 B | 22.662 | 1.435 | 15.79x | 7.994x (`preferred`) |
| `dbsp_graph_delta` | Incremental DBSP Z-set graph delta query, `#ins \| #del` atoms, total sign map, in-place updates | 16,384 | `50173580` | 235,808 B | 1.851 | 1.282 | 1.44x | 7.371x (`preferred`) |

Machine-readable baseline measurements are recorded in [`baseline.json`](baseline.json).

## Running & Verifying

For each benchmark `<name>` in `benchmarks/lang_suite/<name>/`:

```bash
# Format & typecheck (0 errors, 0 warnings)
zedc fmt --check benchmarks/lang_suite/<name>/<name>.zed
zedc check --deny-warnings --dot-assign benchmarks/lang_suite/<name>/<name>.zed

# Build stripped AOT ELF (< 1 MB) & audit
zedc build --strip --opt release --dot-assign -o /tmp/zed_<name> benchmarks/lang_suite/<name>/<name>.zed
zedc check-exe --dot-assign /tmp/zed_<name> benchmarks/lang_suite/<name>/<name>.zed

# Build naive C11 baseline & verify bit-identical parity
gcc -O3 -march=native -std=c11 -Wall -Wextra -Werror benchmarks/lang_suite/<name>/<name>.c -o /tmp/c_<name> -lm
diff -u <(ZED_RT_ASSERT_UNIQUE=1 /tmp/zed_<name> | sed 's/^int://') <(/tmp/c_<name>)

# Core-0 Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 zedc bench --require-pmu --dot-assign benchmarks/lang_suite/<name>/<name>.zed
```
