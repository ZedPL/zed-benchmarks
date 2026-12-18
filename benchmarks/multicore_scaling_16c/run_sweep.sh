#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

ZEDC="${ZEDC:-zedc}"
BUILD_DIR="${BUILD_DIR:-.build}"
CORES="${CORES:-1 2 4 8 12 16}"
SAMPLES="${SAMPLES:-3}"
MAX_CPU="$(nproc)"
PMU_BIN="${BUILD_DIR}/pmu_run"

extract_field() {
  echo "$1" | sed -n "s/.*\"$2\":\([^,}]*\).*/\1/p"
}

calc_ratio() {
  awk -v a="$1" -v b="$2" 'BEGIN { if (b <= 0) printf "0.000"; else printf "%.3f", a / b }'
}

calc_eff() {
  awk -v spd="$1" -v k="$2" 'BEGIN { if (k <= 0) printf "0.000"; else printf "%.3f", spd / k }'
}

median_val() {
  printf "%s\n" "$@" | sort -n | awk '{a[NR]=$1} END { if (NR%2==1) printf "%.3f", a[(NR+1)/2]; else printf "%.3f", (a[NR/2]+a[NR/2+1])/2 }'
}

pin_mask_for() {
  local k="$1"
  local eff="$k"
  if [ "$eff" -gt "$MAX_CPU" ]; then eff="$MAX_CPU"; fi
  if [ "$eff" -le 1 ]; then echo "0"; else echo "0-$((eff - 1))"; fi
}

run_parity_tests() {
  echo "=== [1] 4-Way Parity (--interp == --opt off == --opt release == AOT ELF < 1 MB) + C11 Parity ==="
  local cases=(
    "mandelbrot_tile|--test"
    "par_mergesort|--test"
    "par_dijkstra|--test"
    "par_mapreduce_hash|--test"
  )
  for entry in "${cases[@]}"; do
    local name="${entry%%|*}"
    local args="${entry#*|}"
    local elf="${BUILD_DIR}/${name}_zed"
    local elf_sz
    elf_sz="$(stat -c%s "$elf")"
    if [ "$elf_sz" -ge 1048576 ]; then
      echo "FAIL: ${name}_zed ELF size ${elf_sz} >= 1 MiB"
      exit 1
    fi
    local c_out o_out r_out a_out
    c_out="$(OMP_NUM_THREADS=1 C_THREADS=1 "${BUILD_DIR}/${name}_c" ${args})"
    o_out="$(ZED_RT_ASSERT_UNIQUE=1 "$ZEDC" run --dot-assign --opt off "zed/${name}.zed" -- ${args})"
    r_out="$(ZED_RT_ASSERT_UNIQUE=1 "$ZEDC" run --dot-assign --opt release "zed/${name}.zed" -- ${args})"
    a_out="$(ZED_RT_ASSERT_UNIQUE=1 "$elf" ${args})"
    if [ "$c_out" != "$o_out" ] || [ "$c_out" != "$r_out" ] || [ "$c_out" != "$a_out" ]; then
      echo "4WAY_PARITY_FAIL ${name}:"
      echo "  C11:     $c_out"
      echo "  opt off: $o_out"
      echo "  opt rel: $r_out"
      echo "  AOT ELF: $a_out"
      exit 1
    fi
    for k in 1 2 4 8; do
      local zk ck
      zk="$(ZED_RT_ASSERT_UNIQUE=1 ZED_THREADS="$k" ZED_RT_WORKERS="$k" "$elf" ${args})"
      ck="$(OMP_NUM_THREADS="$k" C_THREADS="$k" "${BUILD_DIR}/${name}_c" ${args})"
      if [ "$zk" != "$c_out" ] || [ "$ck" != "$c_out" ]; then
        echo "THREAD_PARITY_FAIL ${name} k=${k}"
        exit 1
      fi
    done
    echo "PASS 4-WAY+MT ${name} (elf=${elf_sz} B): ${c_out}"
  done
  local p_int p_off p_rel p_aot
  p_int="$(ZED_RT_ASSERT_UNIQUE=1 "$ZEDC" run --dot-assign --interp zed/parity_4way.zed)"
  p_off="$(ZED_RT_ASSERT_UNIQUE=1 "$ZEDC" run --dot-assign --opt off zed/parity_4way.zed)"
  p_rel="$(ZED_RT_ASSERT_UNIQUE=1 "$ZEDC" run --dot-assign --opt release zed/parity_4way.zed)"
  p_aot="$(ZED_RT_ASSERT_UNIQUE=1 "${BUILD_DIR}/parity_4way_zed" | sed 's/^str://')"
  if [ "$p_int" != "$p_off" ] || [ "$p_int" != "$p_rel" ] || [ "$p_int" != "$p_aot" ]; then
    echo "FAIL: parity_4way mismatch"
    exit 1
  fi
  echo "PASS 4-WAY (--interp == --opt off == --opt release == AOT ELF < 1 MB) parity_4way.zed"
  echo "ALL_4WAY_PARITY=PASS" 
}

run_core0_pmu_scaling() {
  echo "=== [2] Core-0 Hardware-PMU 1x -> 8x Scaling Gate (ZED_BENCH_REQUIRE_PMU=1) ==="
  local cases=(
    "mandelbrot_tile|32 256|256 256|10.5"
    "par_mergesort|8192|65536|10.5"
    "par_dijkstra|128|1024|10.5"
    "par_mapreduce_hash|4096|32768|10.5"
  )
  for entry in "${cases[@]}"; do
    IFS='|' read -r name arg1 arg8 cap <<< "$entry"
    local j1 j8 i1 i8 w1 w8 ratio ok
    j1="$(ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 ZED_THREADS=1 ZED_RT_WORKERS=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/${name}_zed" ${arg1} 2>&1 >/dev/null | grep PMU_JSON)"
    j8="$(ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 ZED_THREADS=1 ZED_RT_WORKERS=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/${name}_zed" ${arg8} 2>&1 >/dev/null | grep PMU_JSON)"
    i1="$(extract_field "$j1" instructions)"
    i8="$(extract_field "$j8" instructions)"
    w1="$(extract_field "$j1" wall_ms)"
    w8="$(extract_field "$j8" wall_ms)"
    ratio="$(calc_ratio "$i8" "$i1")"
    ok="$(awk -v r="$ratio" -v c="$cap" 'BEGIN { print (r > 0 && r < c) ? 1 : 0 }')"
    echo "PMU_SCALING ${name}: 1x=${i1} insn (${w1} ms) -> 8x=${i8} insn (${w8} ms) ratio=${ratio}x (cap <${cap}x)"
    if [ "$ok" != "1" ]; then
      echo "FAIL: ${name} exceeded Core-0 PMU scaling cap!"
      exit 1
    fi
  done

  echo "--- Fail-Closed Negative Controls ---"
  local nj1 nj8 ni1 ni8 nratio nok
  nj1="$(ZED_BENCH_REQUIRE_PMU=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/neg_controls_zed" quad 128 2>&1 >/dev/null | grep PMU_JSON)"
  nj8="$(ZED_BENCH_REQUIRE_PMU=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/neg_controls_zed" quad 1024 2>&1 >/dev/null | grep PMU_JSON)"
  ni1="$(extract_field "$nj1" instructions)"
  ni8="$(extract_field "$nj8" instructions)"
  nratio="$(calc_ratio "$ni8" "$ni1")"
  nok="$(awk -v r="$nratio" 'BEGIN { print (r >= 10.5) ? 1 : 0 }')"
  echo "NEG_CTRL quad (O(n^2) must fail <10.5x): 1x=${ni1} -> 8x=${ni8} ratio=${nratio}x"
  if [ "$nok" != "1" ]; then exit 1; fi

  local oj1 oj8 oi1 oi8 oratio ook
  oj1="$(ZED_BENCH_REQUIRE_PMU=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/neg_controls_zed" non_o1 8192 2>&1 >/dev/null | grep PMU_JSON)"
  oj8="$(ZED_BENCH_REQUIRE_PMU=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/neg_controls_zed" non_o1 65536 2>&1 >/dev/null | grep PMU_JSON)"
  oi1="$(extract_field "$oj1" instructions)"
  oi8="$(extract_field "$oj8" instructions)"
  oratio="$(calc_ratio "$oi8" "$oi1")"
  ook="$(awk -v r="$oratio" 'BEGIN { print (r > 1.5) ? 1 : 0 }')"
  echo "NEG_CTRL non_o1 (O(n) must fail <=1.5x): 1x=${oi1} -> 8x=${oi8} ratio=${oratio}x"
  if [ "$ook" != "1" ]; then exit 1; fi
  echo "ALL_CORE0_PMU_GATES=PASS"
}

run_multicore_sweep() {
  echo "=== [3] 1-to-16 Core Hardware-PMU Sweep (host_cpus=${MAX_CPU}, samples=${SAMPLES}) ==="
  local workloads=(
    "mandelbrot_tile|512 512"
    "par_mergesort|131072"
    "par_dijkstra|1024"
    "par_mapreduce_hash|32768"
  )
  echo "WORKLOAD|LANG|CORES|MASK|WALL_MS|SPEEDUP|EFF|CPUS_UTIL|INSNS|CYCLES|IPC|RSS_KB|PARITY"
  for entry in "${workloads[@]}"; do
    local name="${entry%%|*}"
    local args="${entry#*|}"
    local ref_out
    ref_out="$(OMP_NUM_THREADS=1 C_THREADS=1 "${BUILD_DIR}/${name}_c" ${args})"
    for lang in zed c; do
      local bin="${BUILD_DIR}/${name}_${lang}"
      local base_wall=""
      for k in ${CORES}; do
        local mask
        mask="$(pin_mask_for "$k")"
        local walls=()
        local last_json=""
        local parity="OK"
        for ((s=1; s<=SAMPLES; s++)); do
          local tmp_out tmp_err
          tmp_out="$(mktemp)"
          tmp_err="$(mktemp)"
          ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
            ZED_THREADS="$k" ZED_RT_WORKERS="$k" OMP_NUM_THREADS="$k" C_THREADS="$k" \
            "${PMU_BIN}" --cores "$mask" -- "$bin" ${args} >"$tmp_out" 2>"$tmp_err"
          if [ "$(cat "$tmp_out")" != "$ref_out" ]; then parity="FAIL"; fi
          last_json="$(grep PMU_JSON "$tmp_err")"
          walls+=("$(extract_field "$last_json" wall_ms)")
          rm -f "$tmp_out" "$tmp_err"
        done
        local med_wall
        med_wall="$(median_val "${walls[@]}")"
        if [ -z "$base_wall" ]; then base_wall="$med_wall"; fi
        local spd eff insn cyc ipc rss cutil
        spd="$(calc_ratio "$base_wall" "$med_wall")"
        eff="$(calc_eff "$spd" "$k")"
        insn="$(extract_field "$last_json" instructions)"
        cyc="$(extract_field "$last_json" cycles)"
        ipc="$(extract_field "$last_json" ipc)"
        rss="$(extract_field "$last_json" peak_rss_kb)"
        cutil="$(extract_field "$last_json" cpus_util)"
        echo "${name}|${lang}|${k}|${mask}|${med_wall}|${spd}|${eff}|${cutil}|${insn}|${cyc}|${ipc}|${rss}|${parity}"
        if [ "$parity" != "OK" ]; then exit 1; fi
      done
    done
  done
  echo "ALL_MULTICORE_SWEEP=PASS"
}

case "${1:-all}" in
  test) run_parity_tests ;;
  pmu-scaling) run_core0_pmu_scaling ;;
  sweep) run_multicore_sweep ;;
  all)
    run_parity_tests
    run_core0_pmu_scaling
    run_multicore_sweep
    ;;
  *)
    echo "Usage: $0 [test|pmu-scaling|sweep|all]" >&2
    exit 2
    ;;
esac
