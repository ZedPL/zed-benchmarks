CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
ZEDC ?= zedc
OUT_DIR ?= /tmp/physika-bin
ZED_BIN ?= $(OUT_DIR)/physika_zed
ZED_BIN_1C ?= $(OUT_DIR)/physika_zed_1c

.PHONY: all pmu_run physika zed clean

all: pmu_run zed

pmu_run: pmu_run.c
	@mkdir -p $(OUT_DIR)
	$(CC) $(CFLAGS) -o $(OUT_DIR)/pmu_run pmu_run.c

physika:
	bash ./build_physika.sh $(OUT_DIR)

zed:
	@mkdir -p $(OUT_DIR)
	$(ZEDC) build --no-dwarf --opt release --deny-warnings --dot-assign ../zed/main.zed -o $(ZED_BIN)
	$(ZEDC) build --no-dwarf --opt release --single-core --deny-warnings --dot-assign ../zed/main.zed -o $(ZED_BIN_1C)
	@command -v strip >/dev/null 2>&1 && strip $(ZED_BIN) $(ZED_BIN_1C) || true

clean:
	rm -f $(OUT_DIR)/pmu_run $(ZED_BIN) $(ZED_BIN_1C)
