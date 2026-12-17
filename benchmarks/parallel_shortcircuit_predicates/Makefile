ZEDC ?= zedc
CC ?= gcc
CFLAGS ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
BUILD_DIR ?= .build

.PHONY: all build test bench neg chart clean

all: build test

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

build: $(BUILD_DIR)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD_DIR)/pmu_run
	$(CC) $(CFLAGS) c/parallel_shortcircuit_predicates.c -o $(BUILD_DIR)/predicates_c
	strip -s $(BUILD_DIR)/predicates_c
	$(ZEDC) check --deny-warnings --dot-assign zed/parallel_shortcircuit_predicates.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed
	$(ZEDC) build --opt release --strip zed/parallel_shortcircuit_predicates.zed -o $(BUILD_DIR)/predicates_zed
	$(ZEDC) build --opt release zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls

test: build
	@for args in "--test" "scan 8192" "scan 65536" "early 8192" "early 65536"; do \
	  c_out=$$($(BUILD_DIR)/predicates_c $$args); \
	  z_out=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/predicates_zed $$args); \
	  echo "[$$args] C11: $$c_out"; echo "[$$args] Zed: $$z_out"; \
	  test "$$c_out" = "$$z_out" || exit 1; \
	done

bench: build
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_c scan 65536
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_zed scan 8192
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_zed scan 65536
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_c early 65536
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_zed early 8192
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_zed early 65536

neg: build
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 32
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 256

chart: $(BUILD_DIR)
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed
	$(ZEDC) build --opt release zed/chart_svg.zed -o $(BUILD_DIR)/chart_svg
	$(BUILD_DIR)/chart_svg > parallel_shortcircuit_predicates.svg

clean:
	rm -rf $(BUILD_DIR)
