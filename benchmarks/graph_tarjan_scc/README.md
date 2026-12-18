# `graph_tarjan_scc`

Deterministic iterative Tarjan Strongly Connected Components benchmark over a synthesized CSR directed
graph of `V` vertices and `E = 4 * V` edges (`seed = 42`).

## Workload
- **Graph generation**: Deterministic 31-bit LCG (`mul = 1103515245`, `inc = 12345`, `seed = 42`)
  generating 4 outgoing edges per vertex (1/8 global jumps across `0..<V`, 7/8 local clustered jumps
  within `±16`, self-loops redirected to `(u + 1) mod V`).
- **Algorithm**: Zero-recursion iterative Tarjan SCC with explicit DFS call stack and Tarjan component
  stack, strictly $O(V + E) = O(V)$.
- **Output**: Single canonical line `vertices=<V> edges=<4V> sccs=<count> max_scc=<max> chk=<14-hex>`.

## Implementations
- `graph_tarjan_scc.zed`: Pure Zed (`PortCaps = []`) using a single flat `DotAssign` loop with hoisted
  `FlatI64` Perceus `RC=1` arrays, packed 2-edge CSR slots with 2-edge-per-iteration stepping, and
  scalar active-frame lowlink tracking (eliminating `low[]` and `on_stack[]`).
- `graph_tarjan_scc.c`: Clean, idiomatic C11 baseline compiled with
  `gcc -O3 -march=native -flto -ffp-contract=off -std=c11`.

## Usage
```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 graph_tarjan_scc.c -o graph_tarjan_scc_c
./graph_tarjan_scc_c 4096

zedc build --opt release graph_tarjan_scc.zed -o graph_tarjan_scc_zed
./graph_tarjan_scc_zed 4096
```
