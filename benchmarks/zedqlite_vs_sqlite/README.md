# `zedqlite_vs_sqlite` — Pure-Zed SQLite 3 Differential Correctness, Interop & Benchmark Suite

Compares pure-Zed [`libzed.zedqlite`](../../../libzed/src/zedqlite/README.md) against system C `libsqlite3` across differential SQL correctness, two-way `.sqlite` binary file interoperability (`PRAGMA integrity_check == ok` + SHA-256 parity in both directions), optional 5-suite Valgrind Memcheck verification (`0` errors / `0` leaks), and 8 transactional/analytical workloads.

## Pure-Zed Runner (Zero Python, Zero C Shims)

The former Python harness (`run_benchmark.py`) has been completely replaced by the pure-Zed runner:

- **`zedqlite_bench_core.zed`** (`PortCaps = []`, `<= 500L`): CLI option parsing (including `--libzed-framework-root` and `--self-test`), FIPS 180-4 SHA-256 via `libzed.crypto.tls13_key_schedule`, RFC-8259 JSON escaping via `libzed.codec.base`, `WORKLOAD` parsing & multi-sample median aggregation, pure-RT static ELF64 hygiene audit (`NEEDED=0`, `PT_INTERP=0`, `undefs=0`, `forbidden_syms=0`, wrapped `mmap`/`munmap`), differential correctness, two-way `.sqlite` interop verification, and Valgrind log verification.
- **`zedqlite_bench_runner.zed`** (`<= 500L`): Thin OS/FS/process boundary compiling `c/main.c` (`gcc -O3 -ffp-contract=off -lsqlite3 -lm`) and linking `zed/main.zed` into a pure-RT static ELF64 executable (`ld.lld -static -nostdlib --wrap=__rt_sys_mmap --wrap=__rt_sys_munmap`), running all parity/interop/Valgrind/benchmark gates under `ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1`, and emitting RFC-8259 JSON and Markdown reports.
- **`zed.manifest`**: Least-privilege package manifest resolving `libzed` (`../../../libzed`) and confining host grants strictly to `zedqlite_bench_runner`.

## Quick Start

```bash
# Type-check and format-verify all pure-Zed files
make check fmt-check

# Build the pure-RT static runner ELF and execute positive + RED->GREEN self-tests
make self-test

# Run differential correctness, two-way .sqlite interop, ELF audit, and multi-sample benchmark
make bench N=2000 WARMUP=1 SAMPLES=5

# Include 5-case Valgrind Memcheck verification (0 errors / 0 leaks)
make valgrind N=2000 VALGRIND_N=200
```

## CLI Flags (`zedqlite_bench_runner`)

| Flag | Default | Description |
| --- | --- | --- |
| `--self-test` | `false` | Execute built-in positive and negative unit self-tests (`rc=0` on pass) |
| `--bench-dir DIR` | `.` | Path containing `c/main.c` and `zed/main.zed` |
| `--compiler PATH` | `zedc` | Zed compiler binary (e.g. `/tmp/s1_v25`) |
| `--libzed-root DIR` | `../../../libzed` | Override `libzed` repository root (also reads `ZED_LIBZED_DIR`) |
| `--libzed-framework-root DIR` | `""` | Optional split `libzed-framework` root (also reads `ZED_LIBZED_FRAMEWORK_DIR`) |
| `--rt-archive PATH` | env / pure-RT default | Prebuilt `libzed_rt_pure_full.a` static runtime archive |
| `--start-obj PATH` | env / pure-RT default | Prebuilt CRT-free `z20a_start.o` startup object |
| `--n N` | `2000` | Row scale `N` for benchmark workloads |
| `--warmup K` | `1` | Warmup runs per engine |
| `--samples K` | `5` | Measured runs per engine (median reported) |
| `--valgrind` | `false` | Enable 5-case Valgrind Memcheck gate |
| `--valgrind-n N` | `200` | Row scale `N` for Valgrind `--bench` case |
| `--build-dir DIR` | `/tmp/zedqlite_build` | Scratch build & staging directory |
| `--json-out PATH` | `/tmp/zedqlite_vs_sqlite_report.json` | JSON report output path |
| `--md-out PATH` | `/tmp/zedqlite_vs_sqlite_report.md` | Markdown report output path |
