# Linear-Time ReDoS-Free Regex DFA Shootout (Pure Zed vs C11 `-O3`)

Apples-to-apples benchmark suite comparing compiled linear-time ReDoS-free DFA regex
matchers in **Pure Zed** (`zedc build --opt release --strip --dot-assign`) against
idiomatic **C11** (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11`) on pinned
Core 0 (`ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1`).

## Workloads & Bit-Identical Match Spans

| Workload | Input Bytes | Matches | Bit-Identical Span Hash | Regex / Automaton |
|----------|------------:|--------:|------------------------:|-------------------|
| `log_parse` | 33,792 | 768 | `118942052003269` | `[A-Z]{3,6} /[a-z0-9/_-]+ [1-5][0-9]{2} [0-9]+ms` |
| `email_url` | 32,768 | 768 | `268581081152837` | Combined RFC-style email + `http(s)://` URL DFA |
| `redos_ab` | 8,192 | 64 | `120275729828037` | Adversarial `(a+)+b` (`a^63!` vs `a^63b` chunks) |

## Core-0 Hardware-PMU Results (500 iters, `0 B` Zed hot-loop heap)

| Workload | C11 `-O3` Insns | Zed Before | Zed After | Zed vs C11 | `1x -> 8x` Ratio |
|----------|----------------:|-----------:|----------:|-----------:|-----------------:|
| `log_parse` | 201.5M | 721.9M | **587.9M** (`-18.6%`) | 2.92x | `8.00x` PASS |
| `email_url` | 197.8M | 1,000.8M | **943.6M** (`-5.7%`) | 4.77x | `8.00x` PASS |
| `redos_ab` | 37.7M | 95.7M | **21.8M** (`-77.2%`) | **0.58x (1.72x faster!)** | `7.85x` PASS |

![Linear-Time ReDoS-Free Regex DFA Shootout](charts/regex_dfa_shootout.svg)

## Reproducing

```bash
make -C benchmarks/regex_dfa_shootout ZEDC=/path/to/zedc test
make -C benchmarks/regex_dfa_shootout ZEDC=/path/to/zedc bench
make -C benchmarks/regex_dfa_shootout ZEDC=/path/to/zedc chart
```
