# `hurwitz_quat_rotate`

Deterministic batch 3D vector rotation via unit-quaternion Hamilton products (`q * v * conj(q)`) and shortest-arc NLERP/normalization pose stepping, comparing an idiomatic modular C11 baseline (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`) against pure Zed (`zedc build --dot-assign --strip --no-dwarf --opt speed`).

## Workload

- **CLI parameter `N`**: number of sequential quaternion pose steps (clamped to `1..=5,000,000`).
  - `smoke_n = 1,024`
  - `bench_n = 200,000`
- **Per-pose operations**:
  1. Compose `q = quat_norm(quat_mul(q, dq))`.
  2. Rotate `v1 = q * v * conj(q)`.
  3. Blend `qb = quat_nlerp(q, target, 0.125)` (alternating between two fixed unit targets `qt0`, `qt1`).
  4. Rotate `v2 = qb * v1 * conj(qb)`, accumulate `(sx, sy, sz)`, and carry `v = v2`.
- **Output format**: `poses=<N> sx=<%.6f> sy=<%.6f> sz=<%.6f>\n`
  - `smoke_n = 1,024`: `poses=1024 sx=-233.618340 sy=253.986151 sz=-223.522054` (`sha256: ec966912a2e1fe6461ec3cee80cf9211b329045ada4164fcb1fa790a135822fd`)
  - `bench_n = 200,000`: `poses=200000 sx=-2460.300994 sy=2316.819023 sz=-2169.053415` (`sha256: 86ef698507998d7f3ad768148c7d384865412b164ca1138b4b3f30a1997b72d5`)
