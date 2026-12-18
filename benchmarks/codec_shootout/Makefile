# Reproducible Core-0 Hardware-PMU build & benchmark driver for benchmarks/codec_shootout
CC      ?= gcc
CFLAGS  ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
ZEDC    ?= zedc
BUILD   ?= /tmp/codec_shootout_build

.PHONY: all build test bench scale neg chart fmt-check check clean

all: build test bench scale neg chart

$(BUILD):
	mkdir -p $(BUILD)

build: $(BUILD)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD)/pmu_run
	$(CC) $(CFLAGS) c/codec_shootout.c -o $(BUILD)/codec_c
	$(ZEDC) build --strip --dot-assign zed/main.zed -o $(BUILD)/codec_zed
	$(ZEDC) build --strip --dot-assign zed/neg_controls.zed -o $(BUILD)/neg_controls
	$(ZEDC) build --strip --dot-assign zed/chart_svg.zed -o $(BUILD)/chart_svg

test: build
	$(BUILD)/codec_c --test > $(BUILD)/c_test.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/codec_zed --test > $(BUILD)/zed_test.out
	diff -u $(BUILD)/c_test.out $(BUILD)/zed_test.out
	$(BUILD)/codec_c all > $(BUILD)/c_all.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/codec_zed all > $(BUILD)/zed_all.out
	diff -u $(BUILD)/c_all.out $(BUILD)/zed_all.out

bench: build
	@for w in w1 w2 w3 w4 w5 all; do \
	  echo "=== C11 $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 $(BUILD)/pmu_run $(BUILD)/codec_c $$w; \
	  echo "=== ZED $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/codec_zed $$w; \
	done

scale: build
	@for pair in "w1 12500 100000" "w2 131072 1048576" "w3 32768 262144" "w4 32768 262144" "w5 2048 16384"; do \
	  set -- $$pair; \
	  echo "=== ZED $$1 1x ($$2) -> 8x ($$3) ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/codec_zed $$1 $$2; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/codec_zed $$1 $$3; \
	done

neg: build
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/neg_controls alloc 32
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/neg_controls alloc 256

chart: build
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/chart_svg > codec_shootout.svg

fmt-check:
	$(ZEDC) fmt --check zed

check:
	$(ZEDC) check --deny-warnings --dot-assign zed/main.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed

clean:
	rm -rf $(BUILD)
