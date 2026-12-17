#!/usr/bin/env bash
set -euo pipefail

# Reproducible build script for upstream voyager-so/physika (stock shipped flags + native AVX2/FMA)
# Usage: ./build_physika.sh [OUT_DIR] [SRC_DIR]

OUT_DIR="${1:-/tmp/physika-bin}"
SRC_DIR="${2:-/tmp/physika-src}"
REPO_URL="https://github.com/voyager-so/physika.git"

mkdir -p "$OUT_DIR"

if [ ! -d "$SRC_DIR/.git" ]; then
  git clone --depth 1 "$REPO_URL" "$SRC_DIR"
fi

echo "[physika] Building stock binary (shipped Linux x64 flags: SSE4.2, AVX/AVX2/FMA=OFF, GPU=OFF)..."
cmake -S "$SRC_DIR/engine" -B "$SRC_DIR/engine/build-stock" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DUSE_AVX=OFF -DUSE_AVX2=OFF -DUSE_FMADD=OFF -DUSE_F16C=OFF -DUSE_LZCNT=OFF -DUSE_TZCNT=OFF \
  -DJPH_USE_VK=OFF -DJPH_USE_MTL=OFF -DJPH_USE_DX12=OFF
cmake --build "$SRC_DIR/engine/build-stock" --target physika_engine -j"$(nproc)"
cp "$SRC_DIR/engine/build-stock/physika_engine" "$OUT_DIR/physika_engine_stock"
rm -rf "$SRC_DIR/engine/build-stock"

echo "[physika] Building native binary (-O3 -march=native, AVX/AVX2/FMA=ON, GPU=OFF)..."
cmake -S "$SRC_DIR/engine" -B "$SRC_DIR/engine/build-native" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS_RELEASE="-O3 -march=native -DNDEBUG" \
  -DUSE_AVX=ON -DUSE_AVX2=ON -DUSE_FMADD=ON -DUSE_F16C=ON -DUSE_LZCNT=ON -DUSE_TZCNT=ON \
  -DJPH_USE_VK=OFF -DJPH_USE_MTL=OFF -DJPH_USE_DX12=OFF
cmake --build "$SRC_DIR/engine/build-native" --target physika_engine physika_vsim_native -j"$(nproc)"
cp "$SRC_DIR/engine/build-native/physika_engine" "$OUT_DIR/physika_engine_native"
cp "$SRC_DIR/engine/build-native/physika_vsim_native.bin" "$OUT_DIR/physika_vsim_native.bin"
rm -rf "$SRC_DIR/engine/build-native"

echo "[physika] Done:"
ls -lh "$OUT_DIR/physika_engine_stock" "$OUT_DIR/physika_engine_native"
