PYTHON ?= python3
UV := $(shell command -v uv 2>/dev/null)
PLOT_PY = $(if $(UV),$(UV) run --with matplotlib --with seaborn --with pandas python3 -W error,$(PYTHON) -W error)
CORES ?= 1,2,4,8,12,16
PIN_CORES ?= 0
SAMPLES ?= 5
MODE ?= bench
BENCH_OUT = $(if $(filter bench,$(MODE)),results/bench_full.json,results/$(MODE).json)
BENCH_REPORT = $(if $(filter bench,$(MODE)),--report BENCHMARK_REPORT.md,)

.PHONY: all bench bench-zed multicore multicore-pmu multicore-all ml http-arena charts report verify smoke

all: bench multicore ml charts report

bench:
	$(PYTHON) scripts/run_bench.py --mode $(MODE) --samples $(SAMPLES) --pin-cores $(PIN_CORES) --out $(BENCH_OUT) $(BENCH_REPORT)

bench-zed:
	$(PYTHON) scripts/run_bench.py --mode $(MODE) --langs zed --samples $(SAMPLES) --pin-cores $(PIN_CORES) --merge-from results/bench_full.json --out results/bench_full.json --report BENCHMARK_REPORT.md

multicore multicore-pmu:
	$(PYTHON) scripts/run_multicore_scaling.py --mode $(MODE) --cores $(CORES) --require-pmu

multicore-all:
	$(PYTHON) scripts/run_multicore_scaling.py --mode $(MODE) --all-cores --require-pmu

ml:
	$(PYTHON) scripts/run_ml_benchmarks.py --mode $(MODE) --samples $(SAMPLES)

http-arena:
	ZED_BENCH_REQUIRE_PMU=1 $(PYTHON) scripts/run_http_arena.py --samples $(SAMPLES) --out results/http_arena.json --report HTTP_ARENA_REPORT.md

charts:
	$(PLOT_PY) scripts/plot_charts.py
	$(PLOT_PY) scripts/plot_http_arena.py
	$(PLOT_PY) scripts/plot_ml_charts.py
	$(PLOT_PY) scripts/plot_multicore_charts.py

report:
	@if [ -f results/bench_full.json ]; then $(PYTHON) scripts/run_bench.py --render-only results/bench_full.json --report BENCHMARK_REPORT.md --no-charts; fi
	@if [ -f results/scaling_1to16.json ]; then $(PYTHON) scripts/run_scaling_1to16.py --render-only results/scaling_1to16.json --report SCALING_1TO16_REPORT.md --no-charts; fi
	@if [ -f results/http_arena.json ]; then $(PYTHON) scripts/run_http_arena.py --render-only results/http_arena.json --report HTTP_ARENA_REPORT.md --no-charts; fi

verify:
	bash scripts/verify_all.sh --mode smoke

smoke:
	$(PYTHON) scripts/run_multicore_scaling.py --mode smoke --cores 1,2 --allow-wall-fallback
	$(MAKE) charts
