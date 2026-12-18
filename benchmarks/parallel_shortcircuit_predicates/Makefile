ZEDC ?= zedc
CC ?= gcc
CFLAGS ?= -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror
BUILD_DIR ?= .build
PIN ?= taskset -c 0

.PHONY: all build test bench neg chart clean

all: build test

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

build: $(BUILD_DIR)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD_DIR)/pmu_run
	$(CC) $(CFLAGS) c/parallel_shortcircuit_predicates.c -o $(BUILD_DIR)/predicates_c
	strip -s $(BUILD_DIR)/predicates_c
	$(ZEDC) fmt --check zed/parallel_shortcircuit_predicates.zed
	$(ZEDC) fmt --check zed/neg_controls.zed
	$(ZEDC) fmt --check zed/chart_svg.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/parallel_shortcircuit_predicates.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed
	$(ZEDC) build --dot-assign --opt release --strip --no-dwarf \
	  zed/parallel_shortcircuit_predicates.zed -o $(BUILD_DIR)/predicates_zed
	$(ZEDC) check-exe --dot-assign $(BUILD_DIR)/predicates_zed \
	  zed/parallel_shortcircuit_predicates.zed
	$(ZEDC) build --dot-assign --opt release --strip --no-dwarf \
	  zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls

test: build
	@for args in "--test" "scan 8192" "scan 65536" "early 8192" "early 65536"; do \
	  c_out=$$($(BUILD_DIR)/predicates_c $$args); \
	  z_out=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/predicates_zed $$args); \
	  echo "[$$args] C11: $$c_out"; echo "[$$args] Zed: $$z_out"; \
	  test "$$c_out" = "$$z_out" || exit 1; \
	done
	@for mode in "--opt off" "--opt release"; do \
	  c_out=$$($(BUILD_DIR)/predicates_c --test); \
	  r_out=$$(ZED_RT_ASSERT_UNIQUE=1 $(ZEDC) run --dot-assign $$mode \
	    zed/parallel_shortcircuit_predicates.zed -- --test); \
	  echo "[--test $$mode] $$r_out"; \
	  test "$$c_out" = "$$r_out" || exit 1; \
	done
	$(PIN) env ZED_RT_ASSERT_UNIQUE=1 $(ZEDC) run --dot-assign --diff-interp \
	  zed/parallel_shortcircuit_predicates.zed -- --test
	$(PIN) env ZED_RT_ASSERT_UNIQUE=1 $(ZEDC) run --dot-assign --diff-interp \
	  zed/parallel_shortcircuit_predicates.zed -- early 256

bench: build
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_c scan 8192
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_c scan 65536
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_zed scan 8192
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_zed scan 65536
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_c early 8192
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_c early 65536
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_zed early 8192
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(BUILD_DIR)/pmu_run $(BUILD_DIR)/predicates_zed early 65536
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(ZEDC) bench --dot-assign --require-pmu --size 8192 --runs 5 \
	  zed/parallel_shortcircuit_predicates.zed

neg: build
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 64
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 512
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 32
	$(PIN) env ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 256

chart: $(BUILD_DIR)
	$(ZEDC) fmt --check zed/chart_svg.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed
	$(ZEDC) build --dot-assign --opt release --strip --no-dwarf \
	  zed/chart_svg.zed -o $(BUILD_DIR)/chart_svg
	$(BUILD_DIR)/chart_svg > parallel_shortcircuit_predicates.svg

clean:
	rm -rf $(BUILD_DIR)
