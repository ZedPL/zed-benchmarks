# Pure-Zed differential correctness, two-way .sqlite interop, Valgrind, and benchmark driver
# for `benchmarks/zedqlite_vs_sqlite` (zero Python, zero C shims, pure-RT static ELF64).

ZED_COMPILER  ?= /tmp/s1_v25
ZED_LD        ?= ld.lld
OBJCOPY       ?= objcopy
RT_ARCHIVE    ?= /tmp/boot_v27_out/boot/libzed_rt_pure_full.a
START_OBJ     ?= /tmp/boot_v27_out/boot/z20a_start.o
LIBZED_DIR    ?= $(abspath ../../../libzed)
LIBZED_FRAMEWORK_DIR ?= $(abspath ../../../libzed-framework)
BUILD         ?= /tmp/zedqlite_build
RUNNER_BIN    := $(BUILD)/zedqlite_bench_runner
N             ?= 2000
WARMUP        ?= 1
SAMPLES       ?= 5
VALGRIND_N    ?= 200

.PHONY: all check fmt-check build-runner self-test bench valgrind clean

all: check fmt-check self-test bench

$(BUILD):
	mkdir -p $(BUILD)

check:
	$(ZED_COMPILER) check zedqlite_bench_core.zed
	$(ZED_COMPILER) check zedqlite_bench_runner.zed
	$(ZED_COMPILER) check zed/main.zed

fmt-check:
	$(ZED_COMPILER) fmt --check zedqlite_bench_core.zed
	$(ZED_COMPILER) fmt --check zedqlite_bench_runner.zed

build-runner: $(BUILD)
	env -u ZED_S1_VERIFY_LIVE_ZERO $(ZED_COMPILER) emit-obj zedqlite_bench_runner.zed $(BUILD)/zedqlite_bench_runner.o
	$(OBJCOPY) --redefine-sym 'zed$$entry$$zed_main=zed_main' $(BUILD)/zedqlite_bench_runner.o 2>/dev/null || true
	$(ZED_LD) -static -nostdlib --build-id=none -e _start \
		--wrap=__rt_sys_mmap --wrap=__rt_sys_munmap \
		$(START_OBJ) $(BUILD)/zedqlite_bench_runner.o \
		--start-group $(RT_ARCHIVE) --end-group -o $(RUNNER_BIN)
	chmod +x $(RUNNER_BIN)

self-test: build-runner
	ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1 $(RUNNER_BIN) --self-test

bench: build-runner
	ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1 $(RUNNER_BIN) \
		--bench-dir . --compiler $(ZED_COMPILER) --libzed-root $(LIBZED_DIR) \
		--libzed-framework-root $(LIBZED_FRAMEWORK_DIR) \
		--rt-archive $(RT_ARCHIVE) --start-obj $(START_OBJ) \
		--build-dir $(BUILD) --n $(N) --warmup $(WARMUP) --samples $(SAMPLES)

valgrind: build-runner
	ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1 $(RUNNER_BIN) \
		--bench-dir . --compiler $(ZED_COMPILER) --libzed-root $(LIBZED_DIR) \
		--libzed-framework-root $(LIBZED_FRAMEWORK_DIR) \
		--rt-archive $(RT_ARCHIVE) --start-obj $(START_OBJ) \
		--build-dir $(BUILD) --n $(N) --warmup $(WARMUP) --samples $(SAMPLES) \
		--valgrind --valgrind-n $(VALGRIND_N)

clean:
	rm -rf $(BUILD)
