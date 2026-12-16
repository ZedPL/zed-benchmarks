# `s0_json_router`

Deterministic HTTP parameterized path router (12 REST routes) and lightweight JSON payload field extractor handling `N` synthetic requests.

## Workload

- **12 parameterized HTTP routes**:
  - `GET /health`, `GET /api/v1/status`
  - `GET|POST|DELETE /api/v1/items/:id`
  - `GET /api/v1/users/:uid`, `POST /api/v1/users/:uid/profile`
  - `GET|POST /api/v1/accounts/:id/orders/:oid`
  - `GET /api/v1/orgs/:org/projects/:pid`, `PUT /api/v1/orgs/:org/projects/:pid/settings`
  - `GET /api/v1/metrics/:region/nodes/:nid`
  - Plus a deterministic 404 miss route (`/api/v1/unknown/:id`)
- **JSON payload extraction**: Each request carries a compact JSON body (`{"qty":...,"tag":"...","prio":...,"id":...}`); both implementations scan `"qty"`, `"prio"`, and `"tag"` (16-bit byte hash) and fold route IDs, extracted path parameters, and JSON fields into a 56-bit rolling checksum `chk`.
- **Output**: Single canonical line:
  `reqs=<N> matched=<matched> missed=<missed> param_sum=<param_sum> chk=<14-hex>`

## Implementations

- `zed/main.zed`: Pure Zed (`PortCaps = []` on all compute helpers, stdout-only `main`) with `S0`-foldable constant tag map, segment span path routing, and byte-level JSON scanning.
- `c/main.c`: Clean, idiomatic modular C11 baseline compiled with `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`.

## Usage

```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -lm -o s0_json_router_c
./s0_json_router_c 65536

zedc build --opt release zed/main.zed -o s0_json_router_zed
./s0_json_router_zed 65536
```
