# Makefile for benchmarks/json_parse_stream
# Builds and compares the C11 -O3 -march=native baseline against pure-Zed AOT.

CC ?= gcc
CFLAGS ?= -O3 -march=native -flto -ffp-contract=off -Wall -Wextra -Werror -std=c11
ZEDC ?= zedc
N ?= 65536
BUILD_DIR ?= build

C_SRC := c/main.c
ZED_SRC := zed/main.zed
C_BIN := $(BUILD_DIR)/json_parse_stream_c
ZED_BIN := $(BUILD_DIR)/json_parse_stream_zed

.PHONY: all c zed check parity bench clean

all: c zed

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

c: $(C_BIN)

$(C_BIN): $(C_SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $<

zed: $(ZED_BIN)

$(ZED_BIN): $(ZED_SRC) | $(BUILD_DIR)
	$(ZEDC) build --opt release --strip --no-dwarf --dot-assign -o $@ $<

check:
	$(ZEDC) fmt --check $(ZED_SRC)
	$(ZEDC) check --deny-warnings --dot-assign $(ZED_SRC)

parity: c zed check
	@for n in 16 64 8192 $(N); do \
		out_c=$$($(C_BIN) $$n); \
		out_z=$$(ZED_RT_ASSERT_UNIQUE=1 $(ZED_BIN) $$n); \
		if [ "$$out_c" != "$$out_z" ]; then \
			echo "PARITY MISMATCH at N=$$n"; \
			echo "  C11: $$out_c"; \
			echo "  Zed: $$out_z"; \
			exit 1; \
		fi; \
		echo "PASS N=$$n: $$out_z"; \
	done

bench: parity
	@echo "=== C11 (-O3 -march=native -flto) N=$(N) ==="
	@taskset -c 0 $(C_BIN) $(N)
	@echo "=== Zed (AOT release stripped) N=$(N) ==="
	@taskset -c 0 env ZED_RT_ASSERT_UNIQUE=1 $(ZED_BIN) $(N)

clean:
	rm -rf $(BUILD_DIR)
