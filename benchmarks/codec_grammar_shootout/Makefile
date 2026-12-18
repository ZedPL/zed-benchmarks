# Core-0 Hardware-PMU build & benchmark driver for benchmarks/codec_grammar_shootout
CC      ?= gcc
CFLAGS  ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
ZEDC    ?= zedc
BUILD   ?= /tmp/codec_grammar_shootout_build
ZFLAGS  := --strip --dot-assign --deny-warnings --opt release

.PHONY: all build test bench scale neg fmt-check check clean

all: build test bench scale neg

$(BUILD):
	mkdir -p $(BUILD)

build: $(BUILD)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD)/pmu_run
	$(CC) $(CFLAGS) c/codec_grammar_shootout.c -o $(BUILD)/codec_c
	$(ZEDC) build $(ZFLAGS) zed/text_codecs.zed -o $(BUILD)/text_codecs_zed
	$(ZEDC) build $(ZFLAGS) zed/bin_codecs.zed -o $(BUILD)/bin_codecs_zed
	$(ZEDC) build $(ZFLAGS) zed/neg_controls.zed -o $(BUILD)/neg_controls

test: build
	$(BUILD)/codec_c --test > $(BUILD)/c_test.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/text_codecs_zed --test > $(BUILD)/zed_test.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/bin_codecs_zed --test >> $(BUILD)/zed_test.out
	diff -u $(BUILD)/c_test.out $(BUILD)/zed_test.out
	$(BUILD)/codec_c all > $(BUILD)/c_all.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/text_codecs_zed all > $(BUILD)/zed_all.out
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/bin_codecs_zed all >> $(BUILD)/zed_all.out
	diff -u $(BUILD)/c_all.out $(BUILD)/zed_all.out

bench: build
	@for w in w1 w2; do \
	  echo "=== C11 $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 $(BUILD)/pmu_run -- $(BUILD)/codec_c $$w; \
	  echo "=== ZED $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	    $(BUILD)/pmu_run -- $(BUILD)/text_codecs_zed $$w; \
	done
	@for w in w3 w4; do \
	  echo "=== C11 $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 $(BUILD)/pmu_run -- $(BUILD)/codec_c $$w; \
	  echo "=== ZED $$w ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	    $(BUILD)/pmu_run -- $(BUILD)/bin_codecs_zed $$w; \
	done

scale: build
	@for pair in "w1 2048 16384" "w2 2048 16384"; do \
	  set -- $$pair; \
	  echo "=== ZED $$1 1x ($$2) -> 8x ($$3) ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	    $(BUILD)/pmu_run -- $(BUILD)/text_codecs_zed $$1 $$2; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	    $(BUILD)/pmu_run -- $(BUILD)/text_codecs_zed $$1 $$3; \
	done
	@for pair in "w3 8192 65536" "w4 4096 32768"; do \
	  set -- $$pair; \
	  echo "=== ZED $$1 1x ($$2) -> 8x ($$3) ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	    $(BUILD)/pmu_run -- $(BUILD)/bin_codecs_zed $$1 $$2; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	    $(BUILD)/pmu_run -- $(BUILD)/bin_codecs_zed $$1 $$3; \
	done

neg: build
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(BUILD)/pmu_run -- $(BUILD)/neg_controls quad 64
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(BUILD)/pmu_run -- $(BUILD)/neg_controls quad 512
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(BUILD)/pmu_run -- $(BUILD)/neg_controls alloc 32
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	  $(BUILD)/pmu_run -- $(BUILD)/neg_controls alloc 256

fmt-check:
	$(ZEDC) fmt --check zed

check:
	$(ZEDC) check --deny-warnings --dot-assign zed/text_codecs.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/bin_codecs.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed

clean:
	rm -rf $(BUILD)
