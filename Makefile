ZEDC ?= $(shell command -v zedc 2>/dev/null || echo ../zedc/build/cargo/release/zedc)
ZED_LIBZED_DIR ?= $(abspath ../libzed)
CHART_BIN_DIR = build/chart_bins
CORES ?= 1,2,4,8,12,16
PIN_CORES ?= 0
SAMPLES ?= 5
MODE ?= bench
BENCH_OUT = $(if $(filter bench,$(MODE)),results/bench_full.json,results/$(MODE).json)
BENCH_REPORT = $(if $(filter bench,$(MODE)),--report BENCHMARK_REPORT.md,)

.PHONY: all bench bench-zed multicore multicore-pmu multicore-all ml http-arena charts report verify smoke

all: bench multicore ml charts report

bench:
	$(ZEDC) run --dot-assign scripts/run_bench.zed -- --mode $(MODE) --samples $(SAMPLES) --pin-cores $(PIN_CORES) --out $(BENCH_OUT) $(BENCH_REPORT)

bench-zed:
	$(ZEDC) run --dot-assign scripts/run_bench.zed -- --mode $(MODE) --langs zed --samples $(SAMPLES) --pin-cores $(PIN_CORES) --merge-from results/bench_full.json --out results/bench_full.json --report BENCHMARK_REPORT.md

multicore multicore-pmu:
	$(ZEDC) run --dot-assign scripts/run_multicore_scaling.zed -- --mode $(MODE) --cores $(CORES) --require-pmu

multicore-all:
	$(ZEDC) run --dot-assign scripts/run_multicore_scaling.zed -- --mode $(MODE) --all-cores --require-pmu

ml:
	$(ZEDC) run --dot-assign scripts/run_ml_benchmarks.zed -- --mode $(MODE) --samples $(SAMPLES)

http-arena:
	ZED_BENCH_REQUIRE_PMU=1 $(ZEDC) run --dot-assign scripts/run_http_arena.zed -- --samples $(SAMPLES) --out results/http_arena.json --report HTTP_ARENA_REPORT.md

charts:
	@mkdir -p $(CHART_BIN_DIR) charts docs/charts
	@for cli in plot_charts plot_http_arena plot_ml_charts plot_multicore_charts plot_ump_charts; do \
		if ZED_LIBZED_DIR=$(ZED_LIBZED_DIR) $(ZEDC) build --strip --no-dwarf --opt release --deny-warnings --dot-assign -o $(CHART_BIN_DIR)/$$cli scripts/$$cli.zed 2>/dev/null; then \
			$(CHART_BIN_DIR)/$$cli "$$PWD"; \
		else \
			ZED_LIBZED_DIR=$(ZED_LIBZED_DIR) $(ZEDC) run --dot-assign scripts/$$cli.zed -- "$$PWD"; \
		fi; \
	done

report:
	@if [ -f results/bench_full.json ]; then $(ZEDC) run --dot-assign scripts/run_bench.zed -- --render-only results/bench_full.json --report BENCHMARK_REPORT.md --no-charts; fi
	@if [ -f results/scaling_1to16.json ]; then $(ZEDC) run --dot-assign scripts/run_scaling_1to16.zed -- --render-only results/scaling_1to16.json --report SCALING_1TO16_REPORT.md --no-charts; fi
	@if [ -f results/http_arena.json ]; then $(ZEDC) run --dot-assign scripts/run_http_arena.zed -- --render-only results/http_arena.json --report HTTP_ARENA_REPORT.md --no-charts; fi

verify:
	bash scripts/verify_all.sh --mode smoke

smoke:
	$(ZEDC) run --dot-assign scripts/run_multicore_scaling.zed -- --mode smoke --cores 1,2 --allow-wall-fallback
	$(MAKE) charts
