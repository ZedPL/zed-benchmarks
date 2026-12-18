# `regex_nfa_dfa`

Deterministic DFA log matcher scanning `N` generated structured log lines against four patterns:
timestamp, severity tag, hex ID, and `key=value` pairs.

## Workload

- **Four DFA patterns**:
  1. Timestamp: `\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}`
  2. Severity tag: `\[(INFO|WARN|ERROR|FATAL)\]`
  3. Hex ID: `id=0x[0-9a-f]{4,8}`
  4. Key=value pairs: `[a-z]+=[0-9]+` (counts all non-overlapping matches per line)
- **Line synthesis**: Deterministic 31-bit LCG (`seed = 4096`) generates `N` log lines
  (`default N = 65536`), mixing valid and malformed lines to exercise both accepting and rejecting
  DFA paths.
- **Output**: Single canonical line:
  `lines=<N> ts=<ts> sev=<sev> hex=<hex> kv=<kv> chk=<14-hex>`

## Implementations

- `zed/main.zed`: Pure Zed (`PortCaps = []` on all compute helpers, stdout-only `main`) using
  bounded refinement types, packed 7-byte `U56` ASCII streaming chunks, and a bit-packed
  four-DFA state register for zero-heap scanning with bit-exact parity.
- `c/main.c`: Clean, idiomatic modular C11 baseline compiled with
  `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`.

## Usage

```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -lm -o regex_nfa_dfa_c
./regex_nfa_dfa_c 65536

zedc build --strip --no-dwarf --opt release zed/main.zed -o regex_nfa_dfa_zed
./regex_nfa_dfa_zed 65536
```
