# `s0_pe_lut_dispatch`

High-throughput protocol opcode and CRC-16/CCITT nibble transition-table interpreter executing `N` deterministic protocol frames against fixed static rule tables.

## Workload

- **Static tables**: 16-opcode protocol rule tables (`OP_MULT`, `OP_BIAS`, `OP_SHIFT`, `OP_NEXT_MODE`) and a 16-entry CRC-16/CCITT (`0x1021`) nibble lookup table (`CRC16_NIBBLE_LUT`).
- **Frame loop**: Draws `N` deterministic frames `(opcode: 0..=15, payload: 0..=255)` from a 31-bit LCG (`seed = 1337`), updates the 2-bit protocol `mode`, advances the 16-bit CRC-16/CCITT register across both nibbles of `payload`, updates the 31-bit state accumulator `acc`, and folds a 56-bit rolling checksum `chk`.
- **Output**: Single canonical line:
  `steps=<N> mode=<mode> crc=<crc> acc=<acc> chk=<14-hex>`

## Implementations

- `zed/main.zed`: Pure Zed (`PortCaps = []` on all compute helpers, stdout-only `main`) expressing all five static rule and CRC tables as auto-total `S0`-foldable constant maps (`int[0..=15] -> ...`) lowered at compile time with zero runtime map allocation.
- `c/main.c`: Clean, idiomatic modular C11 baseline with runtime-initialized `ProtoTables` struct and `dispatch_frame` interpreter compiled with `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`.

## Usage

```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -lm -o s0_pe_lut_dispatch_c
./s0_pe_lut_dispatch_c 2000000

zedc build --opt release zed/main.zed -o s0_pe_lut_dispatch_zed
./s0_pe_lut_dispatch_zed 2000000
```
