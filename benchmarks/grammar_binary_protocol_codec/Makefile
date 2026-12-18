ZEDC ?= zedc
CC ?= gcc
CFLAGS ?= -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror
BUILD_DIR ?= .build
PMU_CMD = taskset -c 0 $(BUILD_DIR)/pmu_run

.PHONY: all build test bench neg chart clean

all: build test

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

build: $(BUILD_DIR)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD_DIR)/pmu_run
	$(CC) $(CFLAGS) c/grammar_binary_protocol_codec.c -o $(BUILD_DIR)/grammar_c
	strip -s $(BUILD_DIR)/grammar_c
	$(ZEDC) check --deny-warnings --dot-assign zed/grammar_binary_protocol_codec.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed
	$(ZEDC) build --opt release --strip zed/grammar_binary_protocol_codec.zed -o $(BUILD_DIR)/grammar_zed
	$(ZEDC) build --opt release zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls

test: build
	@for arg in --test 8192 65536; do \
	  c_out=$$($(BUILD_DIR)/grammar_c $$arg); \
	  z_out=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/grammar_zed $$arg); \
	  echo "[$$arg] C11: $$c_out"; echo "[$$arg] Zed: $$z_out"; \
	  test "$$c_out" = "$$z_out" || exit 1; \
	done

bench: build
	ZED_BENCH_REQUIRE_PMU=1 $(PMU_CMD) $(BUILD_DIR)/grammar_c 8192
	ZED_BENCH_REQUIRE_PMU=1 $(PMU_CMD) $(BUILD_DIR)/grammar_c 65536
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(PMU_CMD) $(BUILD_DIR)/grammar_zed 8192
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(PMU_CMD) $(BUILD_DIR)/grammar_zed 65536

neg: build
	ZED_BENCH_REQUIRE_PMU=1 $(PMU_CMD) $(BUILD_DIR)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 $(PMU_CMD) $(BUILD_DIR)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 $(PMU_CMD) $(BUILD_DIR)/neg_controls alloc 32
	ZED_BENCH_REQUIRE_PMU=1 $(PMU_CMD) $(BUILD_DIR)/neg_controls alloc 256

chart: $(BUILD_DIR)
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed
	$(ZEDC) build --opt release zed/chart_svg.zed -o $(BUILD_DIR)/chart_svg
	$(BUILD_DIR)/chart_svg > grammar_binary_protocol_codec.svg

clean:
	rm -rf $(BUILD_DIR)
