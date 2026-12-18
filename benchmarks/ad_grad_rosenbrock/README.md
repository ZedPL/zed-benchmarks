# `ad_grad_rosenbrock`

Multi-dimensional Rosenbrock objective and reverse-mode automatic differentiation
gradient descent benchmark (`N` variables, `STEPS = 100` iterations).

## Workload
- **Objective**: $f(x) = \sum_{i=0}^{N-2} \left[100(x_{i+1} - x_i^2)^2 + (1 - x_i)^2\right]$
- **Initialization**: Deterministic dyadic IEEE-754 floats $x_i = -1.25 + 0.125 \cdot (i \bmod 16)$
- **Step**: `STEPS = 100` gradient descent updates with learning rate $\alpha = 5 \times 10^{-4}$
- **Output**: Single canonical line:
  `n=<N> steps=100 loss_u6=<micro-loss> gnorm_u6=<micro-grad-norm> chk=<14-hex>`

## Implementations
- `ad_grad_rosenbrock.zed`: Pure ZedPL using built-in reverse-mode `grad`/`vjp`
  in fused single-pass `DotAssign` loops with Perceus `RC=1` in-place array updates
  (zero separate gradient buffer).
- `ad_grad_rosenbrock.c`: Clean, idiomatic C11 baseline compiled with
  `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`.

## Usage
```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 ad_grad_rosenbrock.c -lm -o ad_grad_rosenbrock_c
./ad_grad_rosenbrock_c 4096

zedc build --opt release ad_grad_rosenbrock.zed -o ad_grad_rosenbrock_zed
./ad_grad_rosenbrock_zed 4096
```
