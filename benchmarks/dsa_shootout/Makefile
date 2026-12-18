ZEDC ?= zedc
CC ?= gcc
CFLAGS ?= -O3 -march=native -std=c11 -Wall -Wextra -Werror
BUILD_DIR ?= .build

ZED_SRCS := \
	zed/hashmap_flatmap.zed \
	zed/dynvec_flatmap.zed \
	zed/bimap_bidir.zed \
	zed/mergesort_dijkstra.zed \
	zed/neg_controls.zed \
	zed/chart_svg.zed

.PHONY: all build-c build-zed build test-c test bench-c bench neg-c neg elf-check chart clean

all: build test

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

build-c: $(BUILD_DIR)
	$(CC) $(CFLAGS) pmu_run.c -o $(BUILD_DIR)/pmu_run
	$(CC) $(CFLAGS) c/dsa_shootout.c -o $(BUILD_DIR)/dsa_shootout_c
	$(CC) $(CFLAGS) c/neg_controls.c -o $(BUILD_DIR)/neg_controls_c
	strip -s $(BUILD_DIR)/dsa_shootout_c

build-zed: $(BUILD_DIR)
	@for f in $(ZED_SRCS); do \
		$(ZEDC) fmt --check "$$f"; \
		$(ZEDC) check --deny-warnings --dot-assign "$$f"; \
	done
	$(ZEDC) build --strip --no-dwarf --opt release --dot-assign zed/hashmap_flatmap.zed -o $(BUILD_DIR)/hashmap_zed
	$(ZEDC) build --strip --no-dwarf --opt release --dot-assign zed/dynvec_flatmap.zed -o $(BUILD_DIR)/dynvec_zed
	$(ZEDC) build --strip --no-dwarf --opt release --dot-assign zed/bimap_bidir.zed -o $(BUILD_DIR)/bimap_zed
	$(ZEDC) build --strip --no-dwarf --opt release --dot-assign zed/mergesort_dijkstra.zed -o $(BUILD_DIR)/mergesort_dijkstra_zed
	$(ZEDC) build --strip --no-dwarf --opt release --dot-assign zed/neg_controls.zed -o $(BUILD_DIR)/neg_controls_zed

build: build-c build-zed

test-c: build-c
	$(BUILD_DIR)/dsa_shootout_c --test --mem

test: build
	@c1=$$($(BUILD_DIR)/dsa_shootout_c hashmap 256); \
	z1=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/hashmap_zed --test); \
	test "$$c1" = "$$z1" && echo "PARITY PASS hashmap: $$c1"; \
	c2=$$($(BUILD_DIR)/dsa_shootout_c dynvec 256); \
	z2=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/dynvec_zed --test); \
	test "$$c2" = "$$z2" && echo "PARITY PASS dynvec: $$c2"; \
	c3=$$($(BUILD_DIR)/dsa_shootout_c bimap 256); \
	z3=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/bimap_zed --test); \
	test "$$c3" = "$$z3" && echo "PARITY PASS bimap: $$c3"; \
	c4=$$($(BUILD_DIR)/dsa_shootout_c mergesort 256); \
	z4=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/mergesort_dijkstra_zed mergesort 256); \
	test "$$c4" = "$$z4" && echo "PARITY PASS mergesort: $$c4"; \
	c5=$$($(BUILD_DIR)/dsa_shootout_c dijkstra 256); \
	z5=$$(ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/mergesort_dijkstra_zed dijkstra 256); \
	test "$$c5" = "$$z5" && echo "PARITY PASS dijkstra: $$c5"

elf-check: build
	@for bin in $(BUILD_DIR)/dsa_shootout_c $(BUILD_DIR)/hashmap_zed $(BUILD_DIR)/dynvec_zed $(BUILD_DIR)/bimap_zed $(BUILD_DIR)/mergesort_dijkstra_zed; do \
		sz=$$(stat -c '%s' "$$bin"); \
		echo "$$bin: $$sz bytes"; \
		test "$$sz" -lt 1048576; \
	done

bench-c: build-c
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c hashmap 4096 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c hashmap 32768 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c dynvec 4096 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c dynvec 32768 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c bimap 4096 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c bimap 32768 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c mergesort 2048 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c mergesort 16384 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c dijkstra 1024 --mem
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dsa_shootout_c dijkstra 8192 --mem

bench: bench-c build-zed
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/hashmap_zed 4096
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/hashmap_zed 32768
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dynvec_zed 4096
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/dynvec_zed 32768
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/bimap_zed 4096
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/bimap_zed 32768
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/mergesort_dijkstra_zed mergesort 2048
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/mergesort_dijkstra_zed mergesort 16384
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/mergesort_dijkstra_zed dijkstra 1024
	ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/mergesort_dijkstra_zed dijkstra 8192

neg-c: build-c
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_c quad 256
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_c quad 2048
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_c alloc 64
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_c alloc 512
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_c sub 4096
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_c sub 32768

neg: neg-c build-zed
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_zed quad 256
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_zed quad 2048
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_zed alloc 64
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_zed alloc 512
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_zed sub 4096
	ZED_BENCH_REQUIRE_PMU=1 $(BUILD_DIR)/pmu_run -- $(BUILD_DIR)/neg_controls_zed sub 32768

chart: $(BUILD_DIR)
	$(ZEDC) check --deny-warnings --dot-assign zed/chart_svg.zed
	$(ZEDC) build --strip --no-dwarf --opt release --dot-assign zed/chart_svg.zed -o $(BUILD_DIR)/chart_svg
	$(BUILD_DIR)/chart_svg > dsa_shootout.svg

clean:
	rm -rf $(BUILD_DIR)
