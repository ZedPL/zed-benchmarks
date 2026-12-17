use std::env;
use std::fs;
use std::path::Path;
use std::process;

use bench_buffa::builders::{
    build_map_owned, build_map_view, build_packed_owned, build_packed_view, build_telemetry_owned,
    build_telemetry_view, build_tree_owned, build_tree_view, build_wide_owned, build_wide_view,
    StaticData,
};
use bench_buffa::checksums::{
    chk_map_lazy, chk_map_owned, chk_map_view, chk_packed_lazy, chk_packed_owned, chk_packed_view,
    chk_telemetry_lazy, chk_telemetry_owned, chk_telemetry_view, chk_tree_lazy, chk_tree_owned,
    chk_tree_view, chk_wide_lazy, chk_wide_owned, chk_wide_view,
};
use bench_buffa::harness::{bench_workload, dump_one, verify_slice, PmuCounter};
use bench_buffa::pb3way::{
    DeepNestedTree, DeepNestedTreeLazyView, DeepNestedTreeView, MapAndStrings,
    MapAndStringsLazyView, MapAndStringsView, PackedVarints, PackedVarintsLazyView,
    PackedVarintsView, TelemetryFlat, TelemetryFlatLazyView, TelemetryFlatView, WideSelectiveRoute,
    WideSelectiveRouteLazyView, WideSelectiveRouteView,
};

macro_rules! verify_file {
    ($dir:expr, $name:expr, $M:ty, $V:ty, $L:ty, $build:expr, $co:expr, $cv:expr, $cl:expr) => {{
        let path = $dir.join(format!("{}.bin", $name));
        match fs::read(&path) {
            Ok(raw) => verify_slice::<$M, $V, $L>($name, &raw, $build, $co, $cv, $cl),
            Err(e) => {
                eprintln!("ERROR: cannot read {}: {e}", path.display());
                false
            }
        }
    }};
}

fn main() {
    let args: Vec<String> = env::args().collect();

    if args.len() >= 3 && args[1] == "--dump-wire" {
        let dir = Path::new(&args[2]);
        let ok = dump_one(
            dir,
            "telemetry_flat",
            build_telemetry_owned,
            chk_telemetry_owned,
        ) && dump_one(dir, "packed_varints", build_packed_owned, chk_packed_owned)
            && dump_one(dir, "deep_nested_tree", build_tree_owned, chk_tree_owned)
            && dump_one(
                dir,
                "wide_selective_route",
                build_wide_owned,
                chk_wide_owned,
            )
            && dump_one(dir, "map_and_strings", build_map_owned, chk_map_owned);
        process::exit(if ok { 0 } else { 1 });
    }

    if args.len() >= 3 && args[1] == "--verify-wire" {
        let dir = Path::new(&args[2]);
        let ok = verify_file!(
            dir,
            "telemetry_flat",
            TelemetryFlat,
            TelemetryFlatView<'_>,
            TelemetryFlatLazyView<'_>,
            build_telemetry_owned,
            chk_telemetry_owned,
            chk_telemetry_view,
            chk_telemetry_lazy
        ) && verify_file!(
            dir,
            "packed_varints",
            PackedVarints,
            PackedVarintsView<'_>,
            PackedVarintsLazyView<'_>,
            build_packed_owned,
            chk_packed_owned,
            chk_packed_view,
            chk_packed_lazy
        ) && verify_file!(
            dir,
            "deep_nested_tree",
            DeepNestedTree,
            DeepNestedTreeView<'_>,
            DeepNestedTreeLazyView<'_>,
            build_tree_owned,
            chk_tree_owned,
            chk_tree_view,
            chk_tree_lazy
        ) && verify_file!(
            dir,
            "wide_selective_route",
            WideSelectiveRoute,
            WideSelectiveRouteView<'_>,
            WideSelectiveRouteLazyView<'_>,
            build_wide_owned,
            chk_wide_owned,
            chk_wide_view,
            chk_wide_lazy
        ) && verify_file!(
            dir,
            "map_and_strings",
            MapAndStrings,
            MapAndStringsView<'_>,
            MapAndStringsLazyView<'_>,
            build_map_owned,
            chk_map_owned,
            chk_map_view,
            chk_map_lazy
        );
        process::exit(if ok { 0 } else { 1 });
    }

    let iters: usize = args
        .get(1)
        .and_then(|s| s.parse::<usize>().ok())
        .filter(|&n| n > 0)
        .unwrap_or(20_000);

    let sd = StaticData::new();
    let pmu = PmuCounter::new();

    bench_workload::<TelemetryFlat, TelemetryFlatView<'_>, TelemetryFlatLazyView<'_>>(
        "telemetry_flat",
        &sd,
        build_telemetry_owned,
        build_telemetry_view,
        chk_telemetry_owned,
        chk_telemetry_view,
        chk_telemetry_lazy,
        iters,
        &pmu,
    );
    bench_workload::<PackedVarints, PackedVarintsView<'_>, PackedVarintsLazyView<'_>>(
        "packed_varints",
        &sd,
        build_packed_owned,
        build_packed_view,
        chk_packed_owned,
        chk_packed_view,
        chk_packed_lazy,
        iters / 4,
        &pmu,
    );
    bench_workload::<DeepNestedTree, DeepNestedTreeView<'_>, DeepNestedTreeLazyView<'_>>(
        "deep_nested_tree",
        &sd,
        build_tree_owned,
        build_tree_view,
        chk_tree_owned,
        chk_tree_view,
        chk_tree_lazy,
        iters / 4,
        &pmu,
    );
    bench_workload::<WideSelectiveRoute, WideSelectiveRouteView<'_>, WideSelectiveRouteLazyView<'_>>(
        "wide_selective_route",
        &sd,
        build_wide_owned,
        build_wide_view,
        chk_wide_owned,
        chk_wide_view,
        chk_wide_lazy,
        iters,
        &pmu,
    );
    bench_workload::<MapAndStrings, MapAndStringsView<'_>, MapAndStringsLazyView<'_>>(
        "map_and_strings",
        &sd,
        build_map_owned,
        build_map_view,
        chk_map_owned,
        chk_map_view,
        chk_map_lazy,
        iters / 2,
        &pmu,
    );
}
