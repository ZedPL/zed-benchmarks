# `tiny_static_hello`

Compile-time `S0`-foldable tiny static executable printing a multi-line banner and its constant-folded 32-bit FNV-1a signature digest, stressing minimal stripped binary size and cold startup overhead.

## Workload

- Computes the 32-bit FNV-1a checksum of the 8-byte ASCII signature `"ZED-T0!\n"` (`1756916472`) and emits a 3-line static banner followed by `chk=1756916472\n`.
- Under `zedc build --strip --no-dwarf --opt release --dot-assign`, S0 Partial Evaluation folds the entire computation and string interpolation into a single constant `stdout` write, emitting a **648-byte** Tier-0 static-syscall Linux ELF64 (`0` `PT_INTERP`, `0` `DT_NEEDED`, `0` RPATH, `0` symbols) that executes in **18 retired user-space instructions**.

## Build & Run

```bash
# C11 dynamic baseline
gcc -O3 -march=native -flto -std=c11 -Wall -Wextra -Werror c/main.c -o tiny_static_hello_c
strip tiny_static_hello_c
./tiny_static_hello_c

# C11 static baseline (size comparison)
gcc -Os -static -std=c11 -Wall -Wextra -Werror c/main.c -o tiny_static_hello_c_static
strip tiny_static_hello_c_static

# Pure Zed (Tier-0 static-syscall ELF64)
zedc build --strip --no-dwarf --opt release --dot-assign zed/main.zed -o tiny_static_hello_zed
./tiny_static_hello_zed

# 4-way Zed parity (interp == opt-off == opt-release == AOT)
zedc run --diff-interp --dot-assign zed/main.zed

# Hardware-PMU O(1) scaling gate
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 1024 --runs 5 zed/main.zed
```

## Canonical Output

```text
Zed Tiny Static Benchmark
Profile: S0-PE Tier-0 Static Syscall ELF64
Zero dynamic loader, zero libc startup.
chk=1756916472
```
