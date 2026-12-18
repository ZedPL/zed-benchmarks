#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

BUILD_DIR="${BUILD_DIR:-.build}"
CORES="${CORES:-1 2 4 8 12 16}"
SAMPLES="${SAMPLES:-3}"
MAX_CPU="$(nproc)"

PMU_BIN="${BUILD_DIR}/pmu_run"

extract_field() {
  local json="$1"
  local key="$2"
  echo "$json" | sed -n "s/.*\"${key}\":\([^,}]*\).*/\1/p"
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
  local eff_k="$k"
  if [ "$eff_k" -gt "$MAX_CPU" ]; then
    eff_k="$MAX_CPU"
  fi
  if [ "$eff_k" -le 1 ]; then
    echo "0"
  else
    echo "0-$((eff_k - 1))"
  fi
}

run_parity_tests() {
  echo "=== [1] Bit-Identical Parity & ZED_RT_ASSERT_UNIQUE=1 Tests ==="
  local cases=(
    "par_fork|--test"
    "par_fork|scan 4096"
    "par_fork|early 4096"
    "par_fold|--test"
    "par_fold|4096"
    "wavefront_2d|--test"
    "wavefront_2d|96 64"
    "sharded_event_loop|--test"
    "sharded_event_loop|512"
    "dbsp_inc_join|--test"
    "dbsp_inc_join|128"
  )
  for entry in "${cases[@]}"; do
    local name="${entry%%|*}"
    local args="${entry#*|}"
    local c_out
    c_out="$(OMP_NUM_THREADS=1 C_THREADS=1 "${BUILD_DIR}/${name}_c" ${args})"
    local c_sha
    c_sha="$(printf "%s\n" "$c_out" | sha256sum | awk '{print $1}')"
    for k in 1 2 4 8; do
      local z_out
      z_out="$(ZED_RT_ASSERT_UNIQUE=1 ZED_THREADS="$k" ZED_RT_WORKERS="$k" "${BUILD_DIR}/${name}_zed" ${args})"
      local c_k_out
      c_k_out="$(OMP_NUM_THREADS="$k" C_THREADS="$k" "${BUILD_DIR}/${name}_c" ${args})"
      if [ "$z_out" != "$c_out" ] || [ "$c_k_out" != "$c_out" ]; then
        echo "PARITY_FAIL ${name} (${args}) k=${k}"
        echo "  C11(k=1): ${c_out}"
        echo "  C11(k=${k}): ${c_k_out}"
        echo "  Zed(k=${k}): ${z_out}"
        exit 1
      fi
    done
    echo "PASS ${name} [${args}] sha256=${c_sha:0:16}... (${c_out})"
  done
  echo "ALL_PARITY_TESTS=PASS"
}

run_core0_pmu_scaling() {
  echo "=== [2] Core-0 Hardware-PMU 1x -> 8x Scaling Gate (ZED_BENCH_REQUIRE_PMU=1) ==="
  local linear_cases=(
    "par_fork|scan 16384|scan 131072|10.5"
    "par_fold|16384|131072|10.5"
    "wavefront_2d|64 128|512 128|10.5"
    "sharded_event_loop|512|4096|10.5"
    "dbsp_inc_join|256|2048|10.5"
  )
  for entry in "${linear_cases[@]}"; do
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
    echo "PMU_LINEAR ${name}: 1x=${i1} insn (${w1} ms) -> 8x=${i8} insn (${w8} ms) ratio=${ratio}x (cap <${cap}x)"
    if [ "$ok" != "1" ]; then
      echo "FAIL: ${name} exceeded Core-0 PMU scaling cap!"
      exit 1
    fi
  done

  echo "--- O(1) Short-Circuit Control (<= 1.5x) ---"
  local ej1 ej8 ei1 ei8 eratio eok
  ej1="$(ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 ZED_THREADS=1 ZED_RT_WORKERS=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/par_fork_zed" early 16384 2>&1 >/dev/null | grep PMU_JSON)"
  ej8="$(ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 ZED_THREADS=1 ZED_RT_WORKERS=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/par_fork_zed" early 131072 2>&1 >/dev/null | grep PMU_JSON)"
  ei1="$(extract_field "$ej1" instructions)"
  ei8="$(extract_field "$ej8" instructions)"
  eratio="$(calc_ratio "$ei8" "$ei1")"
  eok="$(awk -v r="$eratio" 'BEGIN { print (r > 0 && r <= 1.5) ? 1 : 0 }')"
  echo "PMU_O1 par_fork_early: 1x=${ei1} insn -> 8x=${ei8} insn ratio=${eratio}x (cap <=1.5x)"
  if [ "$eok" != "1" ]; then
    echo "FAIL: par_fork early exceeded O(1) scaling cap!"
    exit 1
  fi

  echo "--- Fail-Closed Negative Controls ---"
  local nj1 nj8 ni1 ni8 nratio nok
  nj1="$(ZED_BENCH_REQUIRE_PMU=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/neg_controls_zed" quad 128 2>&1 >/dev/null | grep PMU_JSON)"
  nj8="$(ZED_BENCH_REQUIRE_PMU=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/neg_controls_zed" quad 1024 2>&1 >/dev/null | grep PMU_JSON)"
  ni1="$(extract_field "$nj1" instructions)"
  ni8="$(extract_field "$nj8" instructions)"
  nratio="$(calc_ratio "$ni8" "$ni1")"
  nok="$(awk -v r="$nratio" 'BEGIN { print (r >= 10.5) ? 1 : 0 }')"
  echo "NEG_CTRL quad (O(n^2) must fail <10.5x): 1x=${ni1} -> 8x=${ni8} ratio=${nratio}x"
  if [ "$nok" != "1" ]; then
    echo "FAIL: negative control quad did not trigger fail-closed rejection!"
    exit 1
  fi

  local oj1 oj8 oi1 oi8 oratio ook
  oj1="$(ZED_BENCH_REQUIRE_PMU=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/neg_controls_zed" non_o1 8192 2>&1 >/dev/null | grep PMU_JSON)"
  oj8="$(ZED_BENCH_REQUIRE_PMU=1 "${PMU_BIN}" --pin-core0 -- "${BUILD_DIR}/neg_controls_zed" non_o1 65536 2>&1 >/dev/null | grep PMU_JSON)"
  oi1="$(extract_field "$oj1" instructions)"
  oi8="$(extract_field "$oj8" instructions)"
  oratio="$(calc_ratio "$oi8" "$oi1")"
  ook="$(awk -v r="$oratio" 'BEGIN { print (r > 1.5) ? 1 : 0 }')"
  echo "NEG_CTRL non_o1 (O(n) must fail <=1.5x): 1x=${oi1} -> 8x=${oi8} ratio=${oratio}x"
  if [ "$ook" != "1" ]; then
    echo "FAIL: negative control non_o1 did not trigger fail-closed rejection!"
    exit 1
  fi
  echo "ALL_CORE0_PMU_GATES=PASS"
}

run_multicore_sweep() {
  echo "=== [3] 1-to-16 Core Hardware-PMU Multicore Sweep (host_cpus=${MAX_CPU}, samples=${SAMPLES}) ==="
  local workloads=(
    "par_fork|scan 400000"
    "par_fold|300000"
    "wavefront_2d|1024 1024"
    "sharded_event_loop|16384"
    "dbsp_inc_join|8192"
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
          local cur_out
          cur_out="$(cat "$tmp_out")"
          if [ "$cur_out" != "$ref_out" ]; then
            parity="FAIL"
          fi
          last_json="$(grep PMU_JSON "$tmp_err")"
          walls+=("$(extract_field "$last_json" wall_ms)")
          rm -f "$tmp_out" "$tmp_err"
        done
        local med_wall
        med_wall="$(median_val "${walls[@]}")"
        if [ -z "$base_wall" ]; then
          base_wall="$med_wall"
        fi
        local spd eff insn cyc ipc rss cutil
        spd="$(calc_ratio "$base_wall" "$med_wall")"
        eff="$(calc_eff "$spd" "$k")"
        insn="$(extract_field "$last_json" instructions)"
        cyc="$(extract_field "$last_json" cycles)"
        ipc="$(extract_field "$last_json" ipc)"
        rss="$(extract_field "$last_json" peak_rss_kb)"
        cutil="$(extract_field "$last_json" cpus_util)"
        echo "${name}|${lang}|${k}|${mask}|${med_wall}|${spd}|${eff}|${cutil}|${insn}|${cyc}|${ipc}|${rss}|${parity}"
        if [ "$parity" != "OK" ]; then
          echo "FAIL: parity mismatch on ${name} (${lang}, k=${k})" >&2
          exit 1
        fi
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
