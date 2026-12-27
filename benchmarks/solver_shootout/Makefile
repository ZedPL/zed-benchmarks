# Reproducible Core-0 Hardware-PMU build & benchmark driver for benchmarks/solver_shootout
CC      ?= gcc
CFLAGS  ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
ZEDC    ?= /working_dir/.zed_shared_bin/zedc
BUILD   ?= /tmp/solver_shootout_build
C_SRCS   = c/main.c c/w1_w2.c c/w3_w4.c

.PHONY: all build test bench scale neg fmt-check check clean

all: build test bench scale neg

$(BUILD):
	mkdir -p $(BUILD)

build: $(BUILD)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD)/pmu_run
	$(CC) $(CFLAGS) -DSOLVER_SEPARATE_TU $(C_SRCS) -o $(BUILD)/solver_c -lm
	$(ZEDC) build --strip --dot-assign zed/main.zed -o $(BUILD)/solver_zed
	$(ZEDC) build --strip --dot-assign zed/neg_controls.zed -o $(BUILD)/neg_controls

test: build
	$(BUILD)/solver_c --test > $(BUILD)/c_test.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/solver_zed --test > $(BUILD)/zed_test.out
	diff -u $(BUILD)/c_test.out $(BUILD)/zed_test.out
	$(BUILD)/solver_c all > $(BUILD)/c_all.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/solver_zed all > $(BUILD)/zed_all.out
	diff -u $(BUILD)/c_all.out $(BUILD)/zed_all.out

bench: build
	@for w in w1 w2 w3 w4 all; do \
	  echo "=== C11 $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 $(BUILD)/pmu_run $(BUILD)/solver_c $$w; \
	  echo "=== ZED $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/solver_zed $$w; \
	done

scale: build
	@for pair in "w1 256 2048" "w2 8 64" "w3 4 32" "w4 128 1024"; do \
	  set -- $$pair; \
	  echo "=== ZED $$1 1x ($$2) -> 8x ($$3) ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/solver_zed $$1 $$2; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/solver_zed $$1 $$3; \
	done

neg: build
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/neg_controls alloc 128
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run $(BUILD)/neg_controls alloc 1024

fmt-check:
	$(ZEDC) fmt --check zed

check:
	$(ZEDC) check --deny-warnings --dot-assign zed/main.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed

clean:
	rm -rf $(BUILD)
