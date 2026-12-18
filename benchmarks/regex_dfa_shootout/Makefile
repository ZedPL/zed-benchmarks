ZEDC ?= zedc
CC ?= gcc
CFLAGS := -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra
BUILD := build

.PHONY: all c11 zed test bench chart clean

all: c11 zed

$(BUILD):
	mkdir -p $(BUILD)

c11: $(BUILD)/pmu_run $(BUILD)/bench_c11

$(BUILD)/pmu_run: c/pmu_run.c | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $<

$(BUILD)/bench_c11: c/bench_c11.c | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $<

zed: $(BUILD)/bench_zed $(BUILD)/kernel_parity $(BUILD)/pmu_scaling \
	$(BUILD)/neg_redos $(BUILD)/neg_alloc

$(BUILD)/bench_zed: zed/bench_zed.zed zed/dfa_core.zed zed/dfa_workloads.zed | $(BUILD)
	$(ZEDC) build --opt release --strip --dot-assign -o $@ zed/bench_zed.zed

$(BUILD)/kernel_parity: zed/kernel_parity.zed zed/dfa_core.zed zed/dfa_workloads.zed | $(BUILD)
	$(ZEDC) build --opt release --strip --dot-assign -o $@ zed/kernel_parity.zed

$(BUILD)/pmu_scaling: zed/pmu_scaling.zed zed/dfa_core.zed zed/dfa_workloads.zed | $(BUILD)
	$(ZEDC) build --opt release --strip --dot-assign -o $@ zed/pmu_scaling.zed

$(BUILD)/neg_redos: zed/neg_redos.zed zed/dfa_core.zed | $(BUILD)
	$(ZEDC) build --opt release --strip --dot-assign -o $@ zed/neg_redos.zed

$(BUILD)/neg_alloc: zed/neg_alloc.zed zed/dfa_core.zed | $(BUILD)
	$(ZEDC) build --opt release --strip --dot-assign -o $@ zed/neg_alloc.zed

test: all
	for f in zed/*.zed; do $(ZEDC) fmt --check "$$f"; done
	$(ZEDC) check --deny-warnings --dot-assign zed/bench_zed.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/kernel_parity.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/pmu_scaling.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_redos.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/neg_alloc.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/plot_svg.zed
	ZED_RT_ASSERT_UNIQUE=1 $(ZEDC) run --diff-interp --dot-assign zed/kernel_parity.zed
	$(BUILD)/bench_c11 all 1 1 > $(BUILD)/c11.chk
	ZED_RT_ASSERT_UNIQUE=1 $(BUILD)/bench_zed all 1 1 > $(BUILD)/zed.chk
	diff -u $(BUILD)/c11.chk $(BUILD)/zed.chk
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 taskset -c 0 $(BUILD)/pmu_scaling
	! (ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 taskset -c 0 $(BUILD)/neg_redos)
	! (ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 taskset -c 0 $(BUILD)/neg_alloc)

bench: all
	for wl in log_parse email_url redos_ab; do \
	  echo "=== $$wl C11 ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 $(BUILD)/pmu_run --pin-core0 -- $(BUILD)/bench_c11 $$wl 1 500; \
	  echo "=== $$wl Zed ==="; \
	  ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
	    $(BUILD)/pmu_run --pin-core0 -- $(BUILD)/bench_zed $$wl 1 500; \
	done

chart: $(BUILD)
	mkdir -p charts
	$(ZEDC) build --opt release --strip --dot-assign -o $(BUILD)/plot_svg zed/plot_svg.zed
	$(BUILD)/plot_svg > charts/regex_dfa_shootout.svg

clean:
	rm -rf $(BUILD)
