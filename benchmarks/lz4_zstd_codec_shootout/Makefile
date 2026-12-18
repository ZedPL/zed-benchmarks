ZEDC ?= /working_dir/.zed_shared_bin/zedc
CC ?= gcc
CFLAGS ?= -std=c11 -O3 -march=native -Wall -Wextra -Werror

.PHONY: all check parity pmu neg chart clean

all: check parity pmu neg chart

check:
	$(ZEDC) fmt --check zed/lz4_proto_pipeline.zed
	$(ZEDC) fmt --check zed/neg_controls.zed
	$(ZEDC) fmt --check zed/chart_svg.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/lz4_proto_pipeline.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_controls.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed

parity:
	ZED_RT_ASSERT_UNIQUE=1 $(ZEDC) run --dot-assign --backend cranelift zed/lz4_proto_pipeline.zed
	ZED_RT_ASSERT_UNIQUE=1 $(ZEDC) run --dot-assign --backend cranelift zed/neg_controls.zed
	$(CC) $(CFLAGS) c/lz4_proto_c11.c -o /tmp/lz4_proto_c11
	taskset -c 0 /tmp/lz4_proto_c11
	rm -f /tmp/lz4_proto_c11

pmu:
	ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 $(ZEDC) bench --dot-assign --require-pmu \
	  --json --size 32 --runs 3 zed/lz4_proto_pipeline.zed

neg:
	! ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 $(ZEDC) bench --dot-assign --require-pmu \
	  --json --size 32 --runs 3 zed/neg_controls.zed

chart:
	$(ZEDC) run --dot-assign --backend cranelift zed/chart_svg.zed > lz4_zstd_codec_shootout.svg

clean:
	rm -f /tmp/lz4_proto_c11 /tmp/lz4_zed_aot /tmp/lz4_zed_aot.stripped
