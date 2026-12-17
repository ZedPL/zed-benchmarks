CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
ZEDC ?= zedc
OUT_DIR ?= /tmp/cparity-bin

.PHONY: all pmu_run neg_controls chart clean

all: pmu_run neg_controls

pmu_run: pmu_run.c
	@mkdir -p $(OUT_DIR)
	$(CC) $(CFLAGS) -o $(OUT_DIR)/pmu_run pmu_run.c

neg_controls: neg_controls.zed
	@mkdir -p $(OUT_DIR)
	$(ZEDC) build --strip --no-dwarf --opt release --deny-warnings --dot-assign neg_controls.zed -o $(OUT_DIR)/neg_controls_zed

chart: chart_svg.zed
	$(ZEDC) run --opt release chart_svg.zed > ../../charts/c_parity_shootout.svg

clean:
	rm -f $(OUT_DIR)/pmu_run $(OUT_DIR)/neg_controls_zed
