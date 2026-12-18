# Reproducible Core-0 Hardware-PMU build & benchmark driver for benchmarks/hurwitz_ad_shootout
CC      ?= gcc
CFLAGS  ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
LDLIBS  ?= -lm
ZEDC    ?= zedc
BUILD   ?= /tmp/hurwitz_ad_shootout_build

.PHONY: all build test bench scale neg fmt-check check clean

all: build test bench scale neg

$(BUILD):
	mkdir -p $(BUILD)

build: $(BUILD)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD)/pmu_run
	$(CC) $(CFLAGS) c/hurwitz_ad_shootout.c -o $(BUILD)/hurwitz_ad_c $(LDLIBS)
	$(ZEDC) build --strip --dot-assign zed/main.zed -o $(BUILD)/hurwitz_ad_zed
	$(ZEDC) build --strip --dot-assign zed/neg_controls.zed -o $(BUILD)/neg_controls

test: build
	$(BUILD)/hurwitz_ad_c --test > $(BUILD)/c_test.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/hurwitz_ad_zed --test > $(BUILD)/zed_test.out
	diff -u $(BUILD)/c_test.out $(BUILD)/zed_test.out
	$(BUILD)/hurwitz_ad_c all > $(BUILD)/c_all.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/hurwitz_ad_zed all > $(BUILD)/zed_all.out
	diff -u $(BUILD)/c_all.out $(BUILD)/zed_all.out

bench: build
	@for w in w1 w2 w3 w4 all; do \
	  echo "=== C11 $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 $(BUILD)/pmu_run -- $(BUILD)/hurwitz_ad_c $$w; \
	  echo "=== ZED $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/hurwitz_ad_zed $$w; \
	done

scale: build
	@for pair in "w1 50000 400000" "w2 5000 40000" "w3 2000 16000" "w4 25000 200000"; do \
	  set -- $$pair; \
	  echo "=== ZED $$1 1x ($$2) -> 8x ($$3) ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/hurwitz_ad_zed $$1 $$2; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/pmu_run -- $(BUILD)/hurwitz_ad_zed $$1 $$3; \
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
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed

clean:
	rm -rf $(BUILD)
