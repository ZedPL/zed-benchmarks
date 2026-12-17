# 4-Way Protobuf Benchmark Suite Makefile
# Compares Google C++ (Heap + Arena), Wolaz C++, Rust buffa (owned + view + lazy), and Zed AOT.

ZEDC ?= zedc
CARGO ?= cargo
ITERS ?= 20000
BIN_DIR ?= /tmp/pb4-bin
WIRE_DIR ?= /tmp/pb4-wire

.PHONY: all build build-buffa build-zed test test-buffa test-zed bench chart clean

all: build test

build: build-buffa build-zed

build-buffa:
	cd rust_buffa && RUSTFLAGS="-C target-cpu=native" $(CARGO) build --release

build-zed:
	mkdir -p "$(BIN_DIR)"
	$(ZEDC) check --deny-warnings --dot-assign zed/bench_cli.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/interop_cli.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/kernel_parity.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/pmu_scaling.zed
	$(ZEDC) build --opt release --strip zed/bench_cli.zed -o "$(BIN_DIR)/bench_zed"
	$(ZEDC) build --opt release --strip zed/interop_cli.zed -o "$(BIN_DIR)/interop_zed"
	$(ZEDC) build --opt release --strip zed/kernel_parity.zed -o "$(BIN_DIR)/zed_kernel_parity"
	$(ZEDC) build --opt release --strip zed/pmu_scaling.zed -o "$(BIN_DIR)/zed_pmu_scaling"

test: test-buffa test-zed

test-buffa:
	cd rust_buffa && $(CARGO) fmt --check
	cd rust_buffa && $(CARGO) clippy --all-targets --all-features -- -D warnings
	cd rust_buffa && RUSTDOCFLAGS="-D warnings" $(CARGO) doc --no-deps
	cd rust_buffa && ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 $(CARGO) test

test-zed: build-zed
	ZED_RT_ASSERT_UNIQUE=1 $(ZEDC) run --diff-interp --dot-assign zed/kernel_parity.zed
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 taskset -c 0 "$(BIN_DIR)/zed_pmu_scaling"

bench:
	ZEDC="$(ZEDC)" ITERS="$(ITERS)" ./build_and_run.sh

chart:
	mkdir -p "$(BIN_DIR)"
	$(ZEDC) fmt --check zed/plot_protobuf_3way.zed
	$(ZEDC) check --deny-warnings --dot-assign zed/plot_protobuf_3way.zed
	$(ZEDC) build --opt release --strip zed/plot_protobuf_3way.zed -o "$(BIN_DIR)/plot_protobuf_3way"
	"$(BIN_DIR)/plot_protobuf_3way" > charts/protobuf_3way.svg

clean:
	rm -rf "$(BIN_DIR)" "$(WIRE_DIR)" rust_buffa/target
