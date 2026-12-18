# Reproducible Core-0 Hardware-PMU shootout driver for benchmarks/levenshtein_wavefront
CC      ?= gcc
CFLAGS  ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
ZEDC    ?= zedc
BUILD   ?= /tmp/levenshtein_wavefront_build

.PHONY: all build test bench scale neg fmt-check check clean

all: build test bench scale neg

$(BUILD):
	mkdir -p $(BUILD)

build: $(BUILD)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD)/pmu_run
	$(CC) $(CFLAGS) c/main.c -o $(BUILD)/lev_c
	$(ZEDC) build --strip --dot-assign zed/main.zed -o $(BUILD)/lev_zed
	$(ZEDC) build --strip --dot-assign zed/neg_controls.zed -o $(BUILD)/neg_controls

test: build
	$(BUILD)/lev_c --test > $(BUILD)/c_test.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/lev_zed --test > $(BUILD)/zed_test.out
	diff -u $(BUILD)/c_test.out $(BUILD)/zed_test.out
	$(BUILD)/lev_c all > $(BUILD)/c_all.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/lev_zed all > $(BUILD)/zed_all.out
	diff -u $(BUILD)/c_all.out $(BUILD)/zed_all.out

bench: build
	@for w in ring2 antidiag square all; do \
	  echo "=== C11 $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 $(BUILD)/pmu_run -- $(BUILD)/lev_c $$w; \
	  echo "=== ZED $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/lev_zed $$w; \
	done

scale: build
	@for mode in ring2 antidiag; do \
	  echo "=== ZED $$mode 1x (512x256) -> 8x (4096x256) ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/lev_zed $$mode 512 256; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/lev_zed $$mode 4096 256; \
	done

neg: build
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/neg_controls alloc 32
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/neg_controls alloc 256

fmt-check:
	$(ZEDC) fmt --check zed

check:
	$(ZEDC) check --deny-warnings --dot-assign zed/main.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed

clean:
	rm -rf $(BUILD)
