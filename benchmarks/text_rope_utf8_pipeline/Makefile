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
	$(CC) $(CFLAGS) c/text_rope_utf8_pipeline.c -o $(BUILD_DIR)/text_rope_c
	strip -s $(BUILD_DIR)/text_rope_c
	$(ZEDC) check --deny-warnings --dot-assign zed/text_rope_utf8_pipeline.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed
	$(ZEDC) build --opt release --strip zed/text_rope_utf8_pipeline.zed -o $(BUILD_DIR)/text_rope_zed
	$(ZEDC) build --opt release zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls

test: build
	@for arg in --test 1024 8192; do \
	  c_out=$$($(BUILD_DIR)/text_rope_c $$arg); \
	  z_out=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/text_rope_zed $$arg); \
	  echo "[$$arg] C11: $$c_out"; echo "[$$arg] Zed: $$z_out"; \
	  test "$$c_out" = "$$z_out" || exit 1; \
	done

bench: build
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/text_rope_c 8192
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/text_rope_zed 1024
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/text_rope_zed 8192

neg: build
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 32
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run $(BUILD_DIR)/neg_controls alloc 256

chart: $(BUILD_DIR)
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed
	$(ZEDC) build --opt release zed/chart_svg.zed -o $(BUILD_DIR)/chart_svg
	$(BUILD_DIR)/chart_svg > text_rope_utf8_pipeline.svg

clean:
	rm -rf $(BUILD_DIR)
