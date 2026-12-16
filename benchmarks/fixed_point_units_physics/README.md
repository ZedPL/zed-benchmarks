# `fixed_point_units_physics`

Compile-time dimensional SI units (`with units(...)`) and zero-overhead physical algebra benchmark simulating a coupled 2-mass spring-damper oscillator via symplectic Euler integration over `N` timesteps.

## Workload

- **State:** Positions `x1, x2` (`m`) and velocities `v1, v2` (`m/s`) of two coupled masses (`m1 = 2.0 kg`, `m2 = 4.0 kg`) attached to springs (`k1 = 8.0 N/m`, `k2 = 4.0 N/m`) and linear dampers (`c1 = 0.25 N s m^-1`, `c2 = 0.125 N s m^-1`).
- **Exact dyadic constants:** Time step `dt = 0.0078125 s` (`2^-7`) and all physical parameters are exact binary dyadic `f64` values with zero transcendental calls, yielding bit-exact parity against C11 (`-ffp-contract=off`).
- **Periodic excitation:** Every 64 steps, an alternating `±0.125 m/s` velocity impulse is applied across the two masses so the system remains dynamically active across arbitrary `N`.
- **Dimensional verification:** In Zed, all forces (`N`), accelerations (`m s^-2`), velocities (`m/s`), displacements (`m`), and kinetic/potential energies (`J`) are type-checked at compile time via `with units(...)` and erased to raw `f64` registers at runtime.
- **Output:** Micro-unit (`10^6`) quantized rolling 56-bit checksum, peak/min energy (`uJ`), final displacements (`um`), and final total energy (`uJ`).

## Usage

```bash
# Zed AOT
zedc build --opt release benchmarks/fixed_point_units_physics/zed/main.zed -o /tmp/units_zed
/tmp/units_zed 16384

# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 benchmarks/fixed_point_units_physics/c/main.c -o /tmp/units_c -lm
/tmp/units_c 16384
```
