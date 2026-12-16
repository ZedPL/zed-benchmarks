# `bigint_exact_math`

Exact arbitrary-precision integer arithmetic benchmark comparing an idiomatic modular C11 base-`10^9` limb baseline (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`) against pure Zed's built-in arbitrary-precision `int` (`zedc build --dot-assign --strip --no-dwarf --opt speed`) with zero manual limb math.

## Workload

- **CLI parameter `N`**: number of fixed-bitwidth arbitrary-precision batches (clamped to `1..=100,000`).
  - `smoke_n = 16`
  - `medium_n = 128`
  - `bench_n = 2,000`
- **Per-batch operations (`s = 0..N-1`)**:
  1. Compute exact Fibonacci pair `(F(m), F(m + 1))` at `m = 320 + (s mod 16)` via fast doubling (~222–233 bits).
  2. Compute exact Lucas number `L(m) = 2 * F(m + 1) - F(m)` and exact product `F(m) * L(m) = F(2m)` (~446–467 bits).
  3. Compute exact modular-free factorial sum `(1 + (s mod 7)) * sum_{k=1..=36} k!` (~139–142 bits).
  4. Compute exact modular-free binomial coefficient `C(68 + (s mod 9), 34)` via exact division (~67–75 bits).
  5. Accumulate `total += F(2m) + factorial_sum * binom` into a single exact arbitrary-precision total.
- **Output format**: `steps=<N> digits=<len> total=<exact_decimal>\n`
  - `smoke_n = 16`: `steps=16 digits=140 total=76071418816574509362532217292453724697766920178301698746411357946426772322866521405132344479843613508098480692201412394265054036078080935547` (`sha256: 7c9eda86b9b934e2365dedf930149ded00e68cb5523c3bf841caf172f03e9a4a`)
  - `medium_n = 128`: `steps=128 digits=141 total=608571350532596074900257738339629797582135361426413589971290863571414178583031631684858345601747077648355343540746252796415015140581643200532` (`sha256: f48609975e077d9c92127fa00e0f9efc0856e0ba0f731568d9ebe05093a46e69`)
  - `bench_n = 2,000`: `steps=2000 digits=142 total=9508927352071813670316527161556715587220865022287712343301419743303346540359910309880630437904140247319480164531804524368886670505750848029759` (`sha256: 093a6937d6b4ffe8f29a60bba83e6eca872cf905e6cfc6ec66d08e25f3c25efc`)

## Build & Run

```sh
# C baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -o bigint_c -lm
./bigint_c 2000

# Zed AOT
zedc build --dot-assign --strip --no-dwarf --opt speed -o bigint_zed zed/main.zed
./bigint_zed 2000

# Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 64 zed/main.zed
```
