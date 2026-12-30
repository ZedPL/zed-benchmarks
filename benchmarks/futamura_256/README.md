# `futamura_256`

First-class Zed benchmark port of the **Futamura 256** partial-evaluation and Boolean circuit-cleanup challenge, originally created by Keith Adler at [`https://github.com/keithadler/futamura-256`](https://github.com/keithadler/futamura-256).

## Challenge Overview

One generic elementary cellular automaton (ECA) interpreter `step(rule, l, c, r)` evaluates any 8-bit rule `0..=255` over bit-parallel cell words `(l, c, r)` via the 8-row minterm loop, with zero rule-specific branches, circuits, or lookup tables. Applying the first Futamura projection (`mix(step, N)` in Zed; `always_inline` specialization in C11) produces 256 specialized residual functions `rule_0..rule_255`.

The benchmark measures three complementary dimensions:

1. **Part 1 — Specialization (pass/fail):** Does the interpreter loop, rule byte, and branching vanish completely when `rule` is fixed at compile time?
2. **Part 2 — Circuit Cleanup (operation count & 88-kind NPN symmetry):** How close does the residual Boolean circuit for all 256 rules get to the proven minimum floor of **594** two-input gates (`8 + 30 + 114 + 80 + 24 = 256` rules) and uniform cost across all **88** mirror/complement NPN symmetry kinds?
3. **Compiled Code Size & Throughput:** Apples-to-apples stripped binary / `.text` size of all 256 specialized functions (`rules_only`) and full harness (`main`), plus bit-identical `N`-iteration throughput parity against C11 `-O3`.

## Layout (Zero Python)

- `zed/interp.zed` (`PortCaps = []`): Single generic 8-row minterm interpreter `step(rule, l, c, r)`.
- `zed/rules_lo.zed` / `zed/rules_hi.zed` (`PortCaps = []`): First-class `mix(step_fn, 0..255)` specializations, sequential accumulation (`eval_all_lo` / `eval_all_hi`), and `256 x 8` truth-table self-verification (`verify_lo` / `verify_hi`).
- `zed/rules_only.zed`: Minimal standalone entry point retaining all 256 specialized rules without CLI/stdio overhead for binary-size comparison against `c/rules_only.c`.
- `zed/main.zed`: Deterministic benchmark harness verifying all 256 rules, running `N` xorshift iterations (default `100000`), and printing `futamura_256 n=<N> verified=256 chk=<16-hex>` bit-identically to `c/main.c`.
- `zed/floor_solver.zed` (`PortCaps = []`) & `zed/score_submission.zed`: 100% pure-Zed equivalent of `answer_key.py` + `score.py` — computes the proven floor (`594`, `88` kinds) from scratch via exhaustive BFS, verifies any Futamura 256 submission on all `256 x 8` inputs, and reports operation count, rules at minimum, and 88-kind symmetry.
- `c/main.c` & `c/rules_only.c`: Faithful C11 reference based directly on `keithadler/futamura-256/baseline/rule.c`.

## Scoreboard & Binary Size Baseline

| Compiler / Target | Operations | At Minimum | 88-Kind Symmetry | 256 Rules `.text` (bytes) | `rules_only` `.text` (bytes) | `rules_only` Stripped (bytes) | `main` Stripped (bytes) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Specialization alone (`specialize-only.txt`) | 2,817 | 9 / 256 | 29 / 88 | — | — | — | — |
| Apple clang 21 `-O3` (`clang.txt`) | 1,769 | 43 / 256 | 18 / 88 | — | — | — | — |
| GCC `-O3 -march=native` (`c/rules_only.c`, `c/main.c`) | — | — | — | 36,761 | 44,316 | 63,536 (`.so`) | 72,296 |
| Zed `s1_v25` (baseline, pre-circuit-cleanup) | — | — | — | — | 469,368 (`.o`) | 1,135,024 (static) | 1,327,864 (static) |
| **Zed `v28` (`u64` + `mix` + `bool_dag_synth`, `submissions/zed_v28.txt`)** | **594** | **256 / 256** | **88 / 88** | **4,046** | **78,690** (`99,880` `.o`) | **973,816** (static) | **1,384,872** (static) |
| *Proven floor* | *594* | *256 / 256* | *88 / 88* | — | — | — | — |

## Usage

```bash
make build-c build-zed
make verify
make size
make score SUBMISSION=/path/to/submission.txt
```
