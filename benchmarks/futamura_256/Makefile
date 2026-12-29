CC           ?= gcc
CFLAGS       ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
ZED          ?= s1_v25
ZED_LIBZED   ?= /working_dir/work/libzed
ZED_RT_DIR   ?= /working_dir/tools/rt_wave2_prim
ZED_RT_LIB   ?= $(ZED_RT_DIR)/libzed_rt_pure.a
ZED_START_O  ?= $(ZED_RT_DIR)/zed_start.o
LD           ?= ld
STRIP        ?= strip
BUILD_DIR    ?= build
N            ?= 100000
SUBMISSION   ?= submissions/zed.txt

.PHONY: all build-c build-zed run verify size score clean

all: build-c build-zed

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

build-c: $(BUILD_DIR)
	$(CC) $(CFLAGS) c/main.c -o $(BUILD_DIR)/c_main
	$(CC) $(CFLAGS) -c c/rules_only.c -o $(BUILD_DIR)/c_rules_only.o
	$(CC) $(CFLAGS) -shared c/rules_only.c -o $(BUILD_DIR)/c_rules_only.so

build-zed: $(BUILD_DIR)
	ZED_LIBZED_DIR=$(ZED_LIBZED) $(ZED) check zed/main.zed
	ZED_LIBZED_DIR=$(ZED_LIBZED) $(ZED) check zed/rules_only.zed
	ZED_LIBZED_DIR=$(ZED_LIBZED) $(ZED) check zed/score_submission.zed
	ZED_LIBZED_DIR=$(ZED_LIBZED) $(ZED) emit-obj zed/main.zed $(BUILD_DIR)/zed_main.o
	ZED_LIBZED_DIR=$(ZED_LIBZED) $(ZED) emit-obj zed/rules_only.zed $(BUILD_DIR)/zed_rules_only.o
	ZED_LIBZED_DIR=$(ZED_LIBZED) $(ZED) emit-obj zed/score_submission.zed $(BUILD_DIR)/zed_score.o
	$(LD) -static -o $(BUILD_DIR)/zed_main $(ZED_START_O) $(BUILD_DIR)/zed_main.o $(ZED_RT_LIB)
	$(LD) -static -o $(BUILD_DIR)/zed_rules_only $(ZED_START_O) $(BUILD_DIR)/zed_rules_only.o $(ZED_RT_LIB)
	$(LD) -static -o $(BUILD_DIR)/zed_score $(ZED_START_O) $(BUILD_DIR)/zed_score.o $(ZED_RT_LIB)

run: build-c build-zed
	./$(BUILD_DIR)/c_main $(N)
	ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1 ./$(BUILD_DIR)/zed_main $(N)

verify: build-c build-zed
	@for f in zed/interp.zed zed/rules_lo.zed zed/rules_hi.zed zed/rules_only.zed zed/main.zed zed/floor_solver.zed zed/score_submission.zed; do \
		$(ZED) fmt --check "$$f"; \
	done
	@ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1 ./$(BUILD_DIR)/zed_rules_only
	@c1k="$$(./$(BUILD_DIR)/c_main 1000)"; \
	z1k="$$(ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1 ./$(BUILD_DIR)/zed_main 1000)"; \
	echo "C   (1000): $$c1k"; \
	echo "Zed (1000): $$z1k"; \
	test "$$c1k" = "$$z1k"
	@c100k="$$(./$(BUILD_DIR)/c_main 100000)"; \
	z100k="$$(ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1 ./$(BUILD_DIR)/zed_main 100000)"; \
	echo "C   (100000): $$c100k"; \
	echo "Zed (100000): $$z100k"; \
	test "$$c100k" = "$$z100k"
	@echo "PASS: bit-identical C11 vs Zed parity verified"

size: build-c build-zed
	cp $(BUILD_DIR)/c_main $(BUILD_DIR)/c_main.stripped && $(STRIP) --strip-all $(BUILD_DIR)/c_main.stripped
	cp $(BUILD_DIR)/c_rules_only.so $(BUILD_DIR)/c_rules_only.so.stripped && $(STRIP) --strip-all $(BUILD_DIR)/c_rules_only.so.stripped
	cp $(BUILD_DIR)/zed_main $(BUILD_DIR)/zed_main.stripped && $(STRIP) --strip-all $(BUILD_DIR)/zed_main.stripped
	cp $(BUILD_DIR)/zed_rules_only $(BUILD_DIR)/zed_rules_only.stripped && $(STRIP) --strip-all $(BUILD_DIR)/zed_rules_only.stripped
	stat -c '%n: %s bytes' \
		$(BUILD_DIR)/c_main.stripped \
		$(BUILD_DIR)/c_rules_only.so.stripped \
		$(BUILD_DIR)/zed_main.stripped \
		$(BUILD_DIR)/zed_rules_only.stripped
	size $(BUILD_DIR)/c_main.stripped $(BUILD_DIR)/c_rules_only.o $(BUILD_DIR)/zed_main.stripped $(BUILD_DIR)/zed_rules_only.stripped $(BUILD_DIR)/zed_rules_only.o

score: build-zed
	ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1 ./$(BUILD_DIR)/zed_score $(SUBMISSION)

clean:
	rm -rf $(BUILD_DIR)
