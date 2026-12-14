PYTHON ?= python3
CORES ?= 1,2,4,8,12,16
MODE ?= bench

.PHONY: all bench multicore multicore-all charts verify smoke

all: bench multicore charts

bench:
	$(PYTHON) scripts/run_bench.py --mode $(MODE)

multicore:
	$(PYTHON) scripts/run_multicore_scaling.py --mode $(MODE) --cores $(CORES) --require-pmu

multicore-all:
	$(PYTHON) scripts/run_multicore_scaling.py --mode $(MODE) --all-cores --require-pmu

charts:
	$(PYTHON) scripts/plot_charts.py
	$(PYTHON) scripts/plot_http_arena.py
	$(PYTHON) scripts/plot_ml_charts.py
	$(PYTHON) scripts/plot_multicore_charts.py

verify:
	bash scripts/verify_all.sh --mode smoke

smoke:
	$(PYTHON) scripts/run_multicore_scaling.py --mode smoke --cores 1,2 --allow-wall-fallback
	$(MAKE) charts
