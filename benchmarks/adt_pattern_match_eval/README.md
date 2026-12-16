# `adt_pattern_match_eval`

Deterministic arena-encoded algebraic expression simplifier and bottom-up evaluator comparing idiomatic pure Zed (`adt_pattern_match_eval.zed`) against a clean modular C baseline (`adt_pattern_match_eval.c`).

## Workload
1. **Arena synthesis (`N` nodes):** Generates an acyclic topological expression arena using a 31-bit LCG (`seed = 135792468`) over all 9 expression node variants: `Const`, `Var`, `Neg`, `Add`, `Sub`, `Mul`, `Div` (with zero-divisor guard), `IfGt`, and `Let`.
2. **Repeated simplification & evaluation (`4` passes):**
   - **Simplification pass:** Performs bottom-up constant folding and algebraic identity elimination (`+ 0`, `- 0`, `* 0`, `* 1`, `/ 1`, constant `Neg`, constant `IfGt` branch selection).
   - **Evaluation pass:** Evaluates all `N` nodes bottom-up against a 4-slot mutable environment updated by `Let` bindings, guarding `Div` against zero divisors (`#divByZero -> 7` in Zed; explicit `rhs == 0` guard in C), and folds every node value into a canonical 32-bit FNV-1a digest.

## Build & Run
```bash
# C baseline
gcc -O3 -march=native -flto -Wall -Wextra -Werror adt_pattern_match_eval.c -o adt_pattern_match_eval_c
strip --strip-all adt_pattern_match_eval_c
./adt_pattern_match_eval_c 4096

# Pure Zed (AOT ELF)
zedc fmt --check adt_pattern_match_eval.zed
zedc check --deny-warnings --dot-assign adt_pattern_match_eval.zed
zedc build --strip --opt release --dot-assign adt_pattern_match_eval.zed -o adt_pattern_match_eval_zed
zedc check-exe --dot-assign adt_pattern_match_eval_zed adt_pattern_match_eval.zed
./adt_pattern_match_eval_zed 4096

# Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 512 --runs 5 adt_pattern_match_eval.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 64`: `nodes=64 passes=4 simplified=29 div_guards=4 root_sum=999927 chk=a07bc0d9`
- `N = 512`: `nodes=512 passes=4 simplified=106 div_guards=48 root_sum=999919 chk=f9cf9811`
- `N = 4096`: `nodes=4096 passes=4 simplified=409 div_guards=241 root_sum=0 chk=d9fb5944`
- `N = 65536`: `nodes=65536 passes=4 simplified=4459 div_guards=3260 root_sum=0 chk=da62fc45`
