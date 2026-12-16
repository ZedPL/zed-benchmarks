# `smt_cdcl_sat`

Deterministic batch 3-SAT solver benchmark implementing iterative unit propagation, conflict detection, and decision-level backtracking across three structured formula families.

## Workload

For each instance index `idx` in `0..<N` (`NVARS = 8`, `NCLAUSES = 18`):

- `idx mod 3 == 0` (**Planted SAT**): draws a deterministic 8-bit planted assignment and synthesizes 18 random 3-clauses, flipping literal 0 whenever a clause would otherwise be falsified by the planted model.
- `idx mod 3 == 1` (**Implication-Chain UNSAT**): embeds a 4-step unit/implication contradiction chain (`x1`, `!x1 | x2`, `!x2 | x3`, `!x3 | x4`, `!x4`) alongside random 3-clauses.
- `idx mod 3 == 2` (**Random 3-SAT**): draws 18 unconstrained 3-clauses near the phase-transition ratio (`18 / 8 = 2.25`).

Both the C11 baseline (`c/main.c`) and the pure-Zed implementation (`zed/main.zed`) use identical deterministic 31-bit LCG seeding, identical clause synthesis, and identical unit-propagation + backtracking search order, folding each `(is_sat, model_bitmask)` pair into a 32-bit FNV-1a digest.

## Build & Run

```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o smt_cdcl_sat_c
./smt_cdcl_sat_c 4096

# Pure Zed (stripped AOT)
zedc build --strip --opt release --dot-assign zed/main.zed -o smt_cdcl_sat_zed
./smt_cdcl_sat_zed 4096

# 4-way Zed parity (interp == opt-off == opt-release == AOT)
zedc run --diff-interp --dot-assign zed/main.zed -- 4096

# Hardware-PMU 1x -> 8x linear scaling gate
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 512 --runs 5 zed/main.zed
```

## Canonical Output Parity

| `N` | Expected Output (`C == AOT == opt-release == opt-off == interp`) |
| ---: | :--- |
| `64` | `instances=64 sat=43 unsat=21 props=64 conflicts=105 chk=d951c6d1` |
| `512` | `instances=512 sat=341 unsat=171 props=512 conflicts=855 chk=ed4d2a71` |
| `4096` | `instances=4096 sat=2731 unsat=1365 props=4096 conflicts=6825 chk=ac14c6d1` |
