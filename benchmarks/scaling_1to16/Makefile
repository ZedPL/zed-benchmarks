ZEDC ?= zedc
CC ?= gcc
CFLAGS ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
BUILD_DIR ?= .build
CORES ?= 1 2 4 8 12 16
SAMPLES ?= 3

ZED_SRCS := \
	zed/par_fork.zed \
	zed/par_fold.zed \
	zed/wavefront_2d.zed \
	zed/sharded_event_loop.zed \
	zed/dbsp_inc_join.zed \
	zed/neg_controls.zed

.PHONY: all fmt check doc build test pmu-scaling sweep clean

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
	$(CC) $(CFLAGS) -fopenmp c/par_fork.c -o $(BUILD_DIR)/par_fork_c
	$(CC) $(CFLAGS) -fopenmp c/par_fold.c -o $(BUILD_DIR)/par_fold_c
	$(CC) $(CFLAGS) -fopenmp c/wavefront_2d.c -o $(BUILD_DIR)/wavefront_2d_c
	$(CC) $(CFLAGS) -pthread c/sharded_event_loop.c -o $(BUILD_DIR)/sharded_event_loop_c
	$(CC) $(CFLAGS) -fopenmp c/dbsp_inc_join.c -o $(BUILD_DIR)/dbsp_inc_join_c
	strip -s $(BUILD_DIR)/*_c
	$(ZEDC) build --dot-assign --opt release --strip zed/par_fork.zed -o $(BUILD_DIR)/par_fork_zed
	$(ZEDC) build --dot-assign --opt release --strip zed/par_fold.zed -o $(BUILD_DIR)/par_fold_zed
	$(ZEDC) build --dot-assign --opt release --strip zed/wavefront_2d.zed -o $(BUILD_DIR)/wavefront_2d_zed
	$(ZEDC) build --dot-assign --opt release --strip zed/sharded_event_loop.zed -o $(BUILD_DIR)/sharded_event_loop_zed
	$(ZEDC) build --dot-assign --opt release --strip zed/dbsp_inc_join.zed -o $(BUILD_DIR)/dbsp_inc_join_zed
	$(ZEDC) build --dot-assign --opt release zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls_zed

test: build
	ZEDC="$(ZEDC)" BUILD_DIR="$(BUILD_DIR)" BASH_ENV="" bash ./run_sweep.sh test

pmu-scaling: build
	ZEDC="$(ZEDC)" BUILD_DIR="$(BUILD_DIR)" BASH_ENV="" bash ./run_sweep.sh pmu-scaling

sweep: build
	ZEDC="$(ZEDC)" BUILD_DIR="$(BUILD_DIR)" CORES="$(CORES)" SAMPLES="$(SAMPLES)" BASH_ENV="" bash ./run_sweep.sh sweep

clean:
	rm -rf $(BUILD_DIR)
