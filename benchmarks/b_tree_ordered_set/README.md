# `b_tree_ordered_set`

Deterministic ordered integer set executing `N` interleaved `insert(key)`, `contains(key)`, and `range_count(lo, hi)` operations in `O(log N)` time per operation using an order-statistic AVL tree.

## Workload

- **Interleaved operations (`default N = 65536`)**: Drawn from a 31-bit LCG (`seed = 9001`, key domain `0..262143`):
  - 50% `insert(key)` (returns `1` if inserted, `0` if already present)
  - 25% `contains(key)` (returns `1` if present, `0` otherwise)
  - 25% `range_count(lo, lo + span)` (`span in 1..=4096`) computed in `O(log N)` via subtree-size `count_le(hi) - count_le(lo - 1)`.
- **Output**: Single canonical line:
  `ops=<N> size=<size> found=<found> range_sum=<range_sum> chk=<14-hex>`

## Implementations

- `zed/main.zed`: Pure Zed (`PortCaps = []` on all compute helpers, stdout-only `main`) implementing an iterative arena-backed order-statistic AVL tree with Perceus `RC == 1` in-place updates.
- `c/main.c`: Clean, idiomatic modular C11 pointer-based order-statistic AVL tree (`malloc`/`free`, no custom slab allocator) compiled with `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`.

## Usage

```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -lm -o b_tree_ordered_set_c
./b_tree_ordered_set_c 65536

zedc build --opt release zed/main.zed -o b_tree_ordered_set_zed
./b_tree_ordered_set_zed 65536
```
