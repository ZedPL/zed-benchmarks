ZEDC ?= zedc
CC ?= gcc
CFLAGS ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
BUILD_DIR ?= .build
CORES ?= 1 2 4 8 12 16
SAMPLES ?= 3

ZED_SRCS := \
	zed/mandelbrot_tile.zed \
	zed/par_mergesort.zed \
	zed/par_dijkstra.zed \
	zed/par_mapreduce_hash.zed \
	zed/neg_controls.zed \
	zed/parity_4way.zed \
	zed/chart_svg.zed

.PHONY: all fmt check doc build test pmu-scaling sweep chart clean

all: fmt check doc build test pmu-scaling

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

fmt:
	@for f in $(ZED_SRCS); do \
	  $(ZEDC) fmt --check "$$f" || exit 1; \
	done

check:
	@for f in $(ZED_SRCS); do \
	  $(ZEDC) check --deny-warnings --dot-assign "$$f" || exit 1; \
	done

doc:
	@for f in $(ZED_SRCS); do \
	  $(ZEDC) doc --strict-links "$$f" > /dev/null || exit 1; \
	done

build: $(BUILD_DIR)
	$(CC) -O2 -std=c11 -Wall -Wextra -Werror pmu_run.c -o $(BUILD_DIR)/pmu_run
	$(CC) $(CFLAGS) -fopenmp c/mandelbrot_tile.c -o $(BUILD_DIR)/mandelbrot_tile_c
	$(CC) $(CFLAGS) -fopenmp c/par_mergesort.c -o $(BUILD_DIR)/par_mergesort_c
	$(CC) $(CFLAGS) -pthread c/par_dijkstra.c -o $(BUILD_DIR)/par_dijkstra_c
	$(CC) $(CFLAGS) -fopenmp c/par_mapreduce_hash.c -o $(BUILD_DIR)/par_mapreduce_hash_c
	strip -s $(BUILD_DIR)/*_c
	$(ZEDC) build --dot-assign --opt release --strip zed/mandelbrot_tile.zed -o $(BUILD_DIR)/mandelbrot_tile_zed
	$(ZEDC) build --dot-assign --opt release --strip zed/par_mergesort.zed -o $(BUILD_DIR)/par_mergesort_zed
	$(ZEDC) build --dot-assign --opt release --strip zed/par_dijkstra.zed -o $(BUILD_DIR)/par_dijkstra_zed
	$(ZEDC) build --dot-assign --opt release --strip zed/par_mapreduce_hash.zed -o $(BUILD_DIR)/par_mapreduce_hash_zed
	$(ZEDC) build --dot-assign --opt release zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls_zed
	$(ZEDC) build --dot-assign --opt release --strip zed/parity_4way.zed -o $(BUILD_DIR)/parity_4way_zed

test: build
	ZEDC="$(ZEDC)" BUILD_DIR="$(BUILD_DIR)" BASH_ENV="" bash ./run_sweep.sh test

pmu-scaling: build
	ZEDC="$(ZEDC)" BUILD_DIR="$(BUILD_DIR)" BASH_ENV="" bash ./run_sweep.sh pmu-scaling

sweep: build
	ZEDC="$(ZEDC)" BUILD_DIR="$(BUILD_DIR)" CORES="$(CORES)" SAMPLES="$(SAMPLES)" BASH_ENV="" bash ./run_sweep.sh sweep

chart: $(BUILD_DIR)
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed
	$(ZEDC) build --dot-assign --opt release --strip zed/chart_svg.zed -o $(BUILD_DIR)/chart_svg
	$(BUILD_DIR)/chart_svg > multicore_scaling_16c.svg

clean:
	rm -rf $(BUILD_DIR)
