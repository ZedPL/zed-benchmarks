#!/usr/bin/env bash
# Unified benchmark + Seaborn chart regeneration entrypoint for ZedPL/zed-benchmarks.
#
# Usage:
#   scripts/run_all.sh [--charts-only] [--mode smoke|bench] [--cores 1,2,4,8,16|--all-cores]
#                      [--require-pmu | --allow-wall-fallback]

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

CHARTS_ONLY=0
MODE="bench"
CORES_FLAG="--cores 1,2,4,8,16"
PMU_FLAG="--require-pmu"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --charts-only)
            CHARTS_ONLY=1
            shift
            ;;
        --mode)
            MODE="${2:-bench}"
            shift 2
            ;;
        --cores)
            CORES_FLAG="--cores ${2:-1,2,4,8,16}"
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

if [[ "$CHARTS_ONLY" -eq 0 ]]; then
    python3 scripts/run_bench.py --mode "$MODE"
    # shellcheck disable=SC2086
    python3 scripts/run_multicore_scaling.py --mode "$MODE" $CORES_FLAG $PMU_FLAG --no-charts
fi

python3 scripts/plot_charts.py
python3 scripts/plot_http_arena.py
python3 scripts/plot_ml_charts.py
python3 scripts/plot_multicore_charts.py
echo "All Seaborn charts regenerated cleanly in charts/."
