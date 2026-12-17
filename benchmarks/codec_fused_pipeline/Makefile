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
	$(CC) $(CFLAGS) c/codec_fused_pipeline.c -o $(BUILD_DIR)/codec_c
	$(ZEDC) check --deny-warnings --dot-assign zed/codec_fused_pipeline.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed
	$(ZEDC) build zed/codec_fused_pipeline.zed -o $(BUILD_DIR)/codec_zed
	strip -s $(BUILD_DIR)/codec_zed
	$(ZEDC) build zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls

test: build
	@c_out=$$($(BUILD_DIR)/codec_c --test); \
	z_out=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/codec_zed --test); \
	echo "C11: $$c_out"; echo "Zed: $$z_out"; \
	test "$$c_out" = "$$z_out"

bench: build
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/codec_c 65536
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/codec_zed 65536
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/codec_zed 8192
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/codec_zed 65536

neg: build
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 32
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 256

chart: $(BUILD_DIR)
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed
	$(ZEDC) build zed/chart_svg.zed -o $(BUILD_DIR)/chart_svg
	$(BUILD_DIR)/chart_svg > codec_fused_pipeline.svg

clean:
	rm -rf $(BUILD_DIR)
