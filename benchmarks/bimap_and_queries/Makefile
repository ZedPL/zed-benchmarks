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
	$(CC) $(CFLAGS) c/bimap_and_queries.c -o $(BUILD_DIR)/bimap_c
	$(ZEDC) check --deny-warnings --dot-assign zed/bimap_and_queries.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed
	$(ZEDC) build zed/bimap_and_queries.zed -o $(BUILD_DIR)/bimap_zed
	strip -s $(BUILD_DIR)/bimap_zed
	$(ZEDC) build zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls

test: build
	@c_out=$$($(BUILD_DIR)/bimap_c --test); \
	z_out=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/bimap_zed --test); \
	echo "C11: $$c_out"; echo "Zed: $$z_out"; \
	test "$$c_out" = "$$z_out"

bench: build
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/bimap_c 16384
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/bimap_zed 16384
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/bimap_zed 4096
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/bimap_zed 32768

neg: build
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 32
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 256

chart: $(BUILD_DIR)
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed
	$(ZEDC) build zed/chart_svg.zed -o $(BUILD_DIR)/chart_svg
	$(BUILD_DIR)/chart_svg > bimap_and_queries.svg

clean:
	rm -rf $(BUILD_DIR)
