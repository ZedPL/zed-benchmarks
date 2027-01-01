# `xorfilter` — Xor8 & BinaryFuse8 Static Membership Filters

Faithful C11 (`c/main.c`) and pure-Zed (`zed/{main,xor8,binary_fuse8,hash_util}.zed`) ports of
[FastFilter/xorfilter](https://github.com/FastFilter/xorfilter) (Thomas Mueller Graf & Daniel Lemire).

## What It Benchmarks

For key count `N` (CLI `argv[1]`, default `bench_n = 500000`, `smoke_n = 10000`):

1. **Key & Probe Generation**: Generates `N` deterministic 64-bit member keys and `4 * N` disjoint
   non-member probe keys via `splitmix64` starting from `0x123456789ABCDEF0`.
2. **Xor8** (`xorfilter.go`): Constructs the 3-block Xor8 filter (`~9.84 bits/key`, `~0.39%` FPR) using
   exact `murmur64` + `splitmix64` seeding, Lemire fast-range reduction, 3-way hypergraph peeling, and
   reverse fingerprint assignment; verifies 0 false negatives across all `N` keys, counts false positives
   across all `4 * N` probes, and hashes the fingerprint table with 32-bit FNV-1a.
3. **BinaryFuse8** (`binaryfusefilter.go`): Constructs the 3-wise BinaryFuse8 filter (`~9.18 bits/key`,
   `~0.39%` FPR) using exact segment-length/size-factor calculation, counting-sort bucketing, branchless
   peeling, 128-bit `mulhi` hash projection, and reverse fingerprint assignment; verifies 0 false
   negatives across all `N` keys, counts false positives across `4 * N` probes, and hashes the
   fingerprint table with 32-bit FNV-1a.

## Cross-Language Oracle Parity

Both C11 and Zed match the upstream Go `FastFilter/xorfilter` implementation bit-for-bit on every field
(`cap`, `hits`, `fp`, and 32-bit FNV-1a fingerprint table digest):

- `N = 10000` (`smoke_n`):
  `n=10000 xor8_cap=12330 xor8_hits=10000 xor8_fp=146 xor8_chk=32f3eb74 bf8_cap=12800 bf8_hits=10000 bf8_fp=149 bf8_chk=44bd5b08`
- `N = 500000` (`bench_n`):
  `n=500000 xor8_cap=615030 xor8_hits=500000 xor8_fp=7757 xor8_chk=9ee5561e bf8_cap=573440 bf8_hits=500000 bf8_fp=7863 bf8_chk=4e164b3d`
