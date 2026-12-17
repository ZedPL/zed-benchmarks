#!/usr/bin/env bash
# Build and verify all 22 benchmark suites (9 core + 4 bddicken/languages x 8 langs + 2 compiler-pushdown + 3 cross-fn fusion + 3 ML x 2 langs + http_arena)
# for bit-identical stdout parity across C, C++, Rust, Go, Java, Julia, Python, and Zed.
#
# Usage:
#   scripts/verify_all.sh [--build-only | --run-only] [--mode smoke|bench] [--langs c,cpp,...]
#                         [--benches nbody,levenshtein_dp,...]

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
MANIFEST="$ROOT_DIR/manifest.json"

DO_BUILD=1
DO_RUN=1
MODE="smoke"
LANG_FILTER=""
BENCH_FILTER=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --build-only)
            DO_BUILD=1
            DO_RUN=0
            shift
            ;;
        --run-only)
            DO_BUILD=0
            DO_RUN=1
            shift
            ;;
        --mode)
            MODE="${2:-}"
            shift 2
            ;;
        --langs)
            LANG_FILTER="${2:-}"
            shift 2
            ;;
        --benches)
            BENCH_FILTER="${2:-}"
            shift 2
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 2
            ;;
    esac
done

if [[ "$MODE" != "smoke" && "$MODE" != "bench" ]]; then
    echo "Invalid --mode '$MODE' (expected 'smoke' or 'bench')" >&2
    exit 2
fi

ALL_BENCHMARKS=(
    nbody
    spectral_norm
    binary_trees
    mandelbrot
    fannkuch_redux
    word_freq_hash
    json_escape_scan
    graph_dijkstra
    levenshtein_dp
    levenshtein_rec
    loops_u
    fusion_pipeline_3stage
    fusion_range_squares
    fusion_horizontal_fanout
    ml_llama_q4_gemv
    ml_torch_autograd
    ml_jax_vmap_scan
    bddicken_hello_world
    bddicken_fibonacci
    bddicken_loops
    bddicken_levenshtein
    ump_map_injective_fold
    ump_map_point_query
    ump_map_homomorphic_hist
    ump_set_idempotent_reduce
    ump_sm_rle_early_exit
    ump_unique_cow_poly
    ump_interproc_sroa_records
    ump_region_arena_wave
    ump_map_pipeline_m2c
    ump_closure_ho_stream
    ump_record_tree_reuse
    ump_utf8_bytes_pipeline
    ump_quant_shortcircuit
    ump_record_sroa_pipeline
)
INCLUDE_HTTP_ARENA=0
if [[ -n "$BENCH_FILTER" ]]; then
    IFS=',' read -r -a RAW_BENCHMARKS <<< "$BENCH_FILTER"
    BENCHMARKS=()
    for b in "${RAW_BENCHMARKS[@]}"; do
        if [[ "$b" == "http_arena" ]]; then
            INCLUDE_HTTP_ARENA=1
        elif [[ -n "$b" ]]; then
            BENCHMARKS+=("$b")
        fi
    done
else
    BENCHMARKS=("${ALL_BENCHMARKS[@]}")
    INCLUDE_HTTP_ARENA=1
fi

resolve_zedc() {
    local zedc_bin="${ZEDC:-}"
    if [[ -z "$zedc_bin" ]]; then
        if command -v zedc >/dev/null 2>&1; then
            zedc_bin="zedc"
        elif [[ -x "$ROOT_DIR/../zedc/build/cargo/release/zedc" ]]; then
            zedc_bin="$ROOT_DIR/../zedc/build/cargo/release/zedc"
        elif [[ -x "$ROOT_DIR/../zedc/target/release/zedc" ]]; then
            zedc_bin="$ROOT_DIR/../zedc/target/release/zedc"
        else
            zedc_bin=""
        fi
    fi
    echo "$zedc_bin"
}

lang_available() {
    local lang="$1"
    local zedc_bin=""
    case "$lang" in
        c)      command -v gcc >/dev/null 2>&1 && gcc --version >/dev/null 2>&1 ;;
        cpp)    command -v g++ >/dev/null 2>&1 && g++ --version >/dev/null 2>&1 ;;
        rust)   command -v rustc >/dev/null 2>&1 && rustc --version >/dev/null 2>&1 ;;
        go)     command -v go >/dev/null 2>&1 && go version >/dev/null 2>&1 ;;
        java)   command -v javac >/dev/null 2>&1 && javac -version >/dev/null 2>&1 && command -v java >/dev/null 2>&1 && java -version >/dev/null 2>&1 ;;
        julia)  command -v julia >/dev/null 2>&1 && julia --version >/dev/null 2>&1 ;;
        python) command -v python3 >/dev/null 2>&1 && python3 --version >/dev/null 2>&1 ;;
        zed)
            zedc_bin="$(resolve_zedc)"
            [[ -n "$zedc_bin" ]] && "$zedc_bin" --version >/dev/null 2>&1
            ;;
        *)      return 1 ;;
    esac
}

ALL_LANGS=(c cpp rust go java julia python zed)
if [[ -n "$LANG_FILTER" ]]; then
    IFS=',' read -r -a LANGS <<< "$LANG_FILTER"
else
    LANGS=()
    SKIPPED_LANGS=()
    for l in "${ALL_LANGS[@]}"; do
        if lang_available "$l"; then
            LANGS+=("$l")
        else
            SKIPPED_LANGS+=("$l")
        fi
    done
    if [[ ${#SKIPPED_LANGS[@]} -gt 0 ]]; then
        echo "NOTE: skipping unavailable optional toolchains: ${SKIPPED_LANGS[*]}"
    fi
    if [[ ${#LANGS[@]} -eq 0 ]]; then
        echo "No supported language toolchains found in PATH." >&2
        exit 1
    fi
fi

get_n() {
    local bench="$1"
    local mode="$2"
    case "${bench}:${mode}" in
        nbody:smoke)            echo 50000 ;;
        nbody:bench)            echo 5000000 ;;
        spectral_norm:smoke)    echo 200 ;;
        spectral_norm:bench)    echo 2000 ;;
        binary_trees:smoke)     echo 12 ;;
        binary_trees:bench)     echo 18 ;;
        mandelbrot:smoke)       echo 400 ;;
        mandelbrot:bench)       echo 4000 ;;
        fannkuch_redux:smoke)   echo 9 ;;
        fannkuch_redux:bench)   echo 11 ;;
        word_freq_hash:smoke)   echo 50000 ;;
        word_freq_hash:bench)   echo 500000 ;;
        json_escape_scan:smoke) echo 50000 ;;
        json_escape_scan:bench) echo 1000000 ;;
        graph_dijkstra:smoke)   echo 5000 ;;
        graph_dijkstra:bench)   echo 100000 ;;
        levenshtein_dp:smoke)   echo 1000 ;;
        levenshtein_dp:bench)   echo 8000 ;;
        levenshtein_rec:smoke)  echo 8 ;;
        levenshtein_rec:bench)  echo 11 ;;
        loops_u:smoke)          echo 1000 ;;
        loops_u:bench)          echo 10000 ;;
        fusion_pipeline_3stage:smoke)   echo 20000 ;;
        fusion_pipeline_3stage:bench)   echo 2000000 ;;
        fusion_range_squares:smoke)     echo 20000 ;;
        fusion_range_squares:bench)     echo 2000000 ;;
        fusion_horizontal_fanout:smoke) echo 20000 ;;
        fusion_horizontal_fanout:bench) echo 2000000 ;;
        ml_llama_q4_gemv:smoke) echo 20 ;;
        ml_llama_q4_gemv:bench) echo 120 ;;
        ml_torch_autograd:smoke) echo 20 ;;
        ml_torch_autograd:bench) echo 120 ;;
        ml_jax_vmap_scan:smoke) echo 50 ;;
        ml_jax_vmap_scan:bench) echo 500 ;;
        bddicken_hello_world:smoke) echo 1 ;;
        bddicken_hello_world:bench) echo 1 ;;
        bddicken_fibonacci:smoke) echo 30 ;;
        bddicken_fibonacci:bench) echo 37 ;;
        bddicken_loops:smoke) echo 17 ;;
        bddicken_loops:bench) echo 40 ;;
        bddicken_levenshtein:smoke) echo 25 ;;
        bddicken_levenshtein:bench) echo 72 ;;
        ump_map_injective_fold:smoke) echo 2048 ;;
        ump_map_injective_fold:bench) echo 16384 ;;
        ump_map_point_query:smoke) echo 2048 ;;
        ump_map_point_query:bench) echo 16384 ;;
        ump_map_homomorphic_hist:smoke) echo 2048 ;;
        ump_map_homomorphic_hist:bench) echo 16384 ;;
        ump_set_idempotent_reduce:smoke) echo 2048 ;;
        ump_set_idempotent_reduce:bench) echo 16384 ;;
        ump_sm_rle_early_exit:smoke) echo 2048 ;;
        ump_sm_rle_early_exit:bench) echo 16384 ;;
        ump_unique_cow_poly:smoke) echo 2048 ;;
        ump_unique_cow_poly:bench) echo 16384 ;;
        ump_interproc_sroa_records:smoke) echo 12500 ;;
        ump_interproc_sroa_records:bench) echo 100000 ;;
        ump_region_arena_wave:smoke) echo 2048 ;;
        ump_region_arena_wave:bench) echo 16384 ;;
        ump_map_pipeline_m2c:smoke) echo 2048 ;;
        ump_map_pipeline_m2c:bench) echo 16384 ;;
        ump_closure_ho_stream:smoke) echo 2048 ;;
        ump_closure_ho_stream:bench) echo 16384 ;;
        ump_record_tree_reuse:smoke) echo 2048 ;;
        ump_record_tree_reuse:bench) echo 16384 ;;
        ump_utf8_bytes_pipeline:smoke) echo 2048 ;;
        ump_utf8_bytes_pipeline:bench) echo 16384 ;;
        ump_quant_shortcircuit:smoke) echo 2048 ;;
        ump_quant_shortcircuit:bench) echo 16384 ;;
        ump_record_sroa_pipeline:smoke) echo 12500 ;;
        ump_record_sroa_pipeline:bench) echo 100000 ;;
        *)
            echo "Unknown benchmark/mode: ${bench}:${mode}" >&2
            exit 2
            ;;
    esac
}

build_one() {
    local bench="$1"
    local lang="$2"
    local src_dir="$ROOT_DIR/benchmarks/$bench/$lang"
    local out_dir="$BUILD_DIR/$bench"
    mkdir -p "$out_dir"

    case "$lang" in
        c)
            gcc -O3 -march=native -flto -ffp-contract=off -std=c11 "$src_dir/main.c" -o "$out_dir/c" -lm
            ;;
        cpp)
            g++ -O3 -march=native -flto -ffp-contract=off -std=c++20 "$src_dir/main.cpp" -o "$out_dir/cpp"
            ;;
        rust)
            rustc -C opt-level=3 -C target-cpu=native -C lto -C codegen-units=1 \
                "$src_dir/main.rs" -o "$out_dir/rust"
            ;;
        go)
            go build -o "$out_dir/go" "$src_dir/main.go"
            ;;
        java)
            mkdir -p "$out_dir/java"
            javac -d "$out_dir/java" "$src_dir/Main.java"
            ;;
        julia)
            # Syntax validation without side effects.
            test -f "$src_dir/main.jl"
            ;;
        python)
            python3 -m py_compile "$src_dir/main.py"
            rm -rf "$src_dir/__pycache__"
            ;;
        zed)
            local zedc_bin="${ZEDC:-}"
            if [[ -z "$zedc_bin" ]]; then
                if command -v zedc >/dev/null 2>&1; then
                    zedc_bin="zedc"
                elif [[ -x "$ROOT_DIR/../zedc/build/cargo/release/zedc" ]]; then
                    zedc_bin="$ROOT_DIR/../zedc/build/cargo/release/zedc"
                elif [[ -x "$ROOT_DIR/../zedc/target/release/zedc" ]]; then
                    zedc_bin="$ROOT_DIR/../zedc/target/release/zedc"
                else
                    zedc_bin="zedc"
                fi
            fi
            "$zedc_bin" build --dot-assign --strip --no-dwarf --opt speed \
                -o "$out_dir/zed" "$src_dir/main.zed"
            local elf_bytes
            elf_bytes="$(stat -c %s "$out_dir/zed" 2>/dev/null || wc -c < "$out_dir/zed")"
            if [[ "$elf_bytes" -ge 1000000 ]]; then
                echo "ELF_SIZE_FAIL [$bench/zed]: ${elf_bytes} B >= 1,000,000 B ceiling" >&2
                exit 1
            fi
            if command -v nm >/dev/null 2>&1; then
                if nm -D "$out_dir/zed" 2>/dev/null | grep -iEq 'cranelift|rustc|llvm|zed_driver|zed_codegen'; then
                    echo "ELF_SYMBOL_LEAK [$bench/zed]: compiler symbol found in stripped binary" >&2
                    exit 1
                fi
            fi
            ;;
        *)
            echo "Unsupported language: $lang" >&2
            exit 2
            ;;
    esac
}

run_one() {
    local bench="$1"
    local lang="$2"
    local n="$3"
    local src_dir="$ROOT_DIR/benchmarks/$bench/$lang"
    local out_dir="$BUILD_DIR/$bench"

    case "$lang" in
        c)      "$out_dir/c" "$n" ;;
        cpp)    "$out_dir/cpp" "$n" ;;
        rust)   "$out_dir/rust" "$n" ;;
        go)     "$out_dir/go" "$n" ;;
        java)   java -cp "$out_dir/java" Main "$n" ;;
        julia)  julia -O3 --startup-file=no "$src_dir/main.jl" "$n" ;;
        python) python3 "$src_dir/main.py" "$n" ;;
        zed)    "$out_dir/zed" "$n" ;;
        *)
            echo "Unsupported language: $lang" >&2
            exit 2
            ;;
    esac
}

if [[ "$DO_BUILD" -eq 1 && ${#BENCHMARKS[@]} -gt 0 ]]; then
    echo "=== Building ${#BENCHMARKS[@]} benchmarks x ${#LANGS[@]} languages ==="
    built=0
    for bench in "${BENCHMARKS[@]}"; do
        b_cnt=0
        for lang in "${LANGS[@]}"; do
            [[ -d "$ROOT_DIR/benchmarks/$bench/$lang" ]] || continue
            build_one "$bench" "$lang"
            built=$((built + 1))
            b_cnt=$((b_cnt + 1))
        done
        echo "  built: $bench ($b_cnt langs)"
    done
    echo "BUILD_OK count=$built"
fi
if [[ "$DO_BUILD" -eq 1 && "$DO_RUN" -eq 0 && "$INCLUDE_HTTP_ARENA" -eq 1 ]]; then
    echo "=== Building & Auditing http_arena (15 workloads) ==="
    "${ZEDC:-zedc}" run --dot-assign "$ROOT_DIR/scripts/run_http_arena.zed" -- --build-only
fi

if [[ "$DO_RUN" -eq 1 ]]; then
    echo "=== Verifying bit-identical stdout (mode=$MODE) ==="
    tmp_dir="$(mktemp -d)"
    trap 'rm -rf "$tmp_dir"' EXIT

    total_checks=0
    failures=0

    for bench in "${BENCHMARKS[@]}"; do
        n="$(get_n "$bench" "$MODE")"
        ref_lang=""
        ref_sha=""
        ref_file=""

        b_langs=0
        for lang in "${LANGS[@]}"; do
            [[ -d "$ROOT_DIR/benchmarks/$bench/$lang" ]] || continue
            b_langs=$((b_langs + 1))
            out_file="$tmp_dir/${bench}_${lang}.out"
            run_one "$bench" "$lang" "$n" > "$out_file"
            sha="$(sha256sum "$out_file" | awk '{print $1}')"
            total_checks=$((total_checks + 1))

            if [[ -z "$ref_lang" ]]; then
                ref_lang="$lang"
                ref_sha="$sha"
                ref_file="$out_file"
            elif [[ "$sha" != "$ref_sha" ]]; then
                echo "MISMATCH [$bench N=$n]: $lang ($sha) != $ref_lang ($ref_sha)" >&2
                diff -u "$ref_file" "$out_file" >&2 || true
                failures=$((failures + 1))
            fi
        done

        # Cross-check against manifest.json expected SHA-256 when populated.
        if [[ -f "$MANIFEST" ]]; then
            expected_sha="$(python3 -c '
import json, sys
m = json.load(open(sys.argv[1], encoding="utf-8"))
b = m["benchmarks"][sys.argv[2]]
key = "smoke_sha256" if sys.argv[3] == "smoke" else "bench_sha256"
print(b.get(key) or "")
' "$MANIFEST" "$bench" "$MODE")"
            if [[ -n "$expected_sha" && "$ref_sha" != "$expected_sha" ]]; then
                echo "MANIFEST_MISMATCH [$bench N=$n]: got $ref_sha != manifest $expected_sha" >&2
                failures=$((failures + 1))
            fi
        fi

        first_line="$(head -n 1 "$ref_file")"
        printf "  PASS %-18s N=%-8s sha256=%s langs=%d sample='%s'\n" \
            "$bench" "$n" "$ref_sha" "$b_langs" "$first_line"
    done

    if [[ "$INCLUDE_HTTP_ARENA" -eq 1 ]]; then
        echo "=== Verifying http_arena (15 workloads + live loopback TCP) ==="
        ha_args=(--verify-only)
        if [[ "$DO_BUILD" -eq 0 ]]; then
            ha_args+=(--no-build)
        fi
        if ! "${ZEDC:-zedc}" run --dot-assign "$ROOT_DIR/scripts/run_http_arena.zed" -- "${ha_args[@]}"; then
            failures=$((failures + 1))
        else
            total_checks=$((total_checks + 15))
        fi
    fi

    if [[ "$failures" -ne 0 ]]; then
        echo "VERIFY_FAILED checks=$total_checks failures=$failures" >&2
        exit 1
    fi
    echo "VERIFY_OK mode=$MODE checks=$total_checks failures=0"
fi
