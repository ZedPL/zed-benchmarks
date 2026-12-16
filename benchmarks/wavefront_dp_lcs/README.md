# `wavefront_dp_lcs`

Deterministic 2D weighted Longest Common Subsequence (LCS) wavefront dynamic programming benchmark over two 16-symbol integer sequences (`a[0..rows]`, `b[0..cols]`).

## Workload

- **Sequence generation**: Single 31-bit LCG stream (`seed = 42`, `s' = (s * 1103515245 + 12345) & 0x7fffffff`, symbol `(s >> 16) & 15`) generating `a` of length `rows` and `b` of length `cols` (default `cols = rows`, `rows = 1000`).
- **Recurrence**: 2D weighted LCS score table `S[i][j]` with `S[i][0] = S[0][j] = 0`:
  - `match_gain = 2 + (a[i - 1] & 3)` (weights `2..=5`)
  - `S[i][j] = max(S[i - 1][j], S[i][j - 1], S[i - 1][j - 1] + match_gain)` when `a[i - 1] == b[j - 1]`, else `max(S[i - 1][j], S[i][j - 1])`.
- **Output**: Single canonical line:
  `rows=<rows> cols=<cols> score=<S[rows][cols]> row_chk=<14-hex> col_chk=<14-hex>`

## Implementations

- `zed/main.zed`: Pure Zed (`PortCaps = []` on all compute helpers, stdout-only `main`) using two rolling rows of length `cols + 1` with Perceus `RC == 1` in-place row reuse (`dst.set(j + 1, cand)` + row swap).
- `c/main.c`: Clean, idiomatic C11 two-row rolling DP baseline compiled with `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`.

## Usage

```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -lm -o wavefront_dp_lcs_c
./wavefront_dp_lcs_c 1000

zedc build --opt release zed/main.zed -o wavefront_dp_lcs_zed
./wavefront_dp_lcs_zed 1000
```
