#!/usr/bin/env bash
# Unified benchmark + Seaborn chart regeneration entrypoint for ZedPL/zed-benchmarks.
#
# Usage:
#   scripts/run_all.sh [--charts-only] [--zed-only] [--with-http-arena]
#                      [--mode smoke|bench] [--pin-cores 0] [--samples 5]
#                      [--cores 1,2,4,8,12,16|--all-cores]
#                      [--require-pmu | --allow-wall-fallback]

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

CHARTS_ONLY=0
ZED_ONLY=0
WITH_HTTP_ARENA=0
ZEDC="${ZEDC:-zedc}"
MODE="bench"
PIN_CORES="0"
SAMPLES=""
CORES_FLAG="--cores 1,2,4,8,12,16"
PMU_FLAG="--require-pmu"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --charts-only)
            CHARTS_ONLY=1
            shift
            ;;
        --zed-only)
            ZED_ONLY=1
            shift
            ;;
        --with-http-arena)
            WITH_HTTP_ARENA=1
            shift
            ;;
        --mode)
            MODE="${2:-bench}"
            shift 2
            ;;
        --pin-cores)
            PIN_CORES="${2:-}"
            shift 2
            ;;
        --samples)
            SAMPLES="${2:-}"
            shift 2
            ;;
        --cores)
            CORES_FLAG="--cores ${2:-1,2,4,8,12,16}"
            shift 2
            ;;
        --all-cores)
            CORES_FLAG="--all-cores"
            shift
            ;;
        --require-pmu)
            PMU_FLAG="--require-pmu"
            shift
            ;;
        --allow-wall-fallback)
            PMU_FLAG="--allow-wall-fallback"
            shift
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 2
            ;;
    esac
done

if [[ -z "$SAMPLES" ]]; then
    if [[ "$MODE" == "bench" ]]; then
        SAMPLES=5
    else
        SAMPLES=3
    fi
fi

if command -v uv >/dev/null 2>&1; then
    PLOT_CMD=(uv run --with matplotlib --with seaborn --with pandas python3 -W error)
else
    PLOT_CMD=(python3 -W error)
fi

if [[ "$CHARTS_ONLY" -eq 0 ]]; then
    BENCH_ARGS=(--mode "$MODE" --samples "$SAMPLES" --no-charts)
    if [[ -n "$PIN_CORES" ]]; then
        BENCH_ARGS+=(--pin-cores "$PIN_CORES")
    fi
    if [[ "$MODE" == "bench" ]]; then
        BENCH_ARGS+=(--out results/bench_full.json --report BENCHMARK_REPORT.md)
        if [[ "$ZED_ONLY" -eq 1 ]]; then
            BENCH_ARGS+=(--langs zed --merge-from results/bench_full.json)
        fi
    else
        if [[ "$ZED_ONLY" -eq 1 ]]; then
            BENCH_ARGS+=(--langs zed)
        fi
    fi
    "$ZEDC" run --dot-assign scripts/run_bench.zed -- "${BENCH_ARGS[@]}"
    # shellcheck disable=SC2086
    "$ZEDC" run --dot-assign scripts/run_multicore_scaling.zed -- --mode "$MODE" --samples "$SAMPLES" $CORES_FLAG $PMU_FLAG --no-charts
    "$ZEDC" run --dot-assign scripts/run_ml_benchmarks.zed -- --mode "$MODE" --samples "$SAMPLES" --no-charts
    if [[ "$WITH_HTTP_ARENA" -eq 1 ]]; then
        if [[ "$PMU_FLAG" == "--require-pmu" ]]; then
            ZED_BENCH_REQUIRE_PMU=1 "$ZEDC" run --dot-assign scripts/run_http_arena.zed -- --samples "$SAMPLES" --out results/http_arena.json --report HTTP_ARENA_REPORT.md
        else
            "$ZEDC" run --dot-assign scripts/run_http_arena.zed -- --samples "$SAMPLES" --out results/http_arena.json --report HTTP_ARENA_REPORT.md
        fi
    fi
fi

"${PLOT_CMD[@]}" scripts/plot_charts.py
"${PLOT_CMD[@]}" scripts/plot_http_arena.py
"${PLOT_CMD[@]}" scripts/plot_ml_charts.py
"${PLOT_CMD[@]}" scripts/plot_multicore_charts.py
if [[ "$MODE" == "bench" && -f results/bench_full.json ]]; then
    "$ZEDC" run --dot-assign scripts/run_bench.zed -- --render-only results/bench_full.json --report BENCHMARK_REPORT.md --no-charts
fi
if [[ -f results/scaling_1to16.json ]]; then
    "$ZEDC" run --dot-assign scripts/run_scaling_1to16.zed -- --render-only results/scaling_1to16.json --report SCALING_1TO16_REPORT.md --no-charts
fi
if [[ -f results/http_arena.json ]]; then
    "$ZEDC" run --dot-assign scripts/run_http_arena.zed -- --render-only results/http_arena.json --report HTTP_ARENA_REPORT.md --no-charts
fi
echo "All Seaborn charts and Markdown reports regenerated cleanly in charts/, docs/charts/, and *_REPORT.md."
