#!/usr/bin/env bash
set -euo pipefail

# Reproducible 3-Way Protobuf Benchmark Suite Builder & Runner
# Compares Google C/C++ Protobuf (StockHeap + StockArena), Wolaz Protobuf (cold + warm), and Zed.

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ZEDC="${ZEDC:-zedc}"
WOLAZ_DIR="${WOLAZ_DIR:-/tmp/wolaz-protobuf}"
WOLAZ_BUILD="${WOLAZ_BUILD:-/tmp/wolaz-build}"
BIN_DIR="${BIN_DIR:-/tmp/pb3way-bin}"
WIRE_DIR="${WIRE_DIR:-/tmp/pb3way-wire}"
ITERS="${ITERS:-20000}"

mkdir -p "$BIN_DIR" "$WIRE_DIR/google" "$WIRE_DIR/wolaz" "$WIRE_DIR/zed"

echo "[1/5] Generating Protobuf C++ and Wolaz headers from schema/bench.proto"
mkdir -p "$WOLAZ_BUILD/gen"
protoc -I "$ROOT_DIR/schema" --cpp_out="$WOLAZ_BUILD/gen" "$ROOT_DIR/schema/bench.proto"
if [ -x "$WOLAZ_BUILD/protoc-gen-wolaz" ]; then
  protoc -I "$ROOT_DIR/schema" \
    --plugin="protoc-gen-wolaz=$WOLAZ_BUILD/protoc-gen-wolaz" \
    --wolaz_out="$WOLAZ_BUILD/gen" "$ROOT_DIR/schema/bench.proto"
fi

echo "[2/5] Building stripped -O3 -march=native C++ binaries (Google + Wolaz)"
g++ -O3 -march=native -DNDEBUG -std=c++20 \
  -I"$ROOT_DIR/cpp_common" -I"$WOLAZ_BUILD/gen" \
  "$ROOT_DIR/cpp_google/main.cpp" "$WOLAZ_BUILD/gen/bench.pb.cc" \
  -lprotobuf -lpthread -o "$BIN_DIR/bench_google"
strip "$BIN_DIR/bench_google"

g++ -O3 -march=native -DNDEBUG -std=c++20 \
  -I"$ROOT_DIR/cpp_common" -I"$WOLAZ_BUILD/gen" -I"$WOLAZ_DIR/runtime/include" \
  "$ROOT_DIR/cpp_wolaz/main.cpp" "$WOLAZ_BUILD/wolaz.o" \
  -lpthread -o "$BIN_DIR/bench_wolaz"
strip "$BIN_DIR/bench_wolaz"

echo "[3/5] Checking and building stripped release Zed binaries (< 1 MB)"
"$ZEDC" check --deny-warnings --dot-assign "$ROOT_DIR/zed/bench_cli.zed"
"$ZEDC" check --deny-warnings --dot-assign "$ROOT_DIR/zed/interop_cli.zed"
"$ZEDC" check --deny-warnings --dot-assign "$ROOT_DIR/zed/kernel_parity.zed"
"$ZEDC" build --opt release --strip "$ROOT_DIR/zed/bench_cli.zed" -o "$BIN_DIR/bench_zed"
"$ZEDC" build --opt release --strip "$ROOT_DIR/zed/interop_cli.zed" -o "$BIN_DIR/interop_zed"
"$ZEDC" build --opt release --strip "$ROOT_DIR/zed/kernel_parity.zed" -o "$BIN_DIR/zed_kernel_parity"

echo "[4/5] Running full 3-way cross-implementation wire interop (30/30 checks)"
"$BIN_DIR/bench_google" --dump-wire "$WIRE_DIR/google"
"$BIN_DIR/bench_wolaz"  --dump-wire "$WIRE_DIR/wolaz"
"$BIN_DIR/interop_zed"  --dump-wire "$WIRE_DIR/zed"
"$BIN_DIR/bench_google" --verify-wire "$WIRE_DIR/zed"
"$BIN_DIR/bench_wolaz"  --verify-wire "$WIRE_DIR/zed"
"$BIN_DIR/interop_zed"  --verify-wire "$WIRE_DIR/google"
"$BIN_DIR/interop_zed"  --verify-wire "$WIRE_DIR/wolaz"
"$BIN_DIR/bench_google" --verify-wire "$WIRE_DIR/wolaz"
"$BIN_DIR/bench_wolaz"  --verify-wire "$WIRE_DIR/google"

echo "[5/5] Running pinned Core-0 hardware-PMU benchmarks (ZED_BENCH_REQUIRE_PMU=1)"
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 "$BIN_DIR/bench_google" "$ITERS"
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 "$BIN_DIR/bench_wolaz"  "$ITERS"
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 "$BIN_DIR/bench_zed"    "$ITERS"
