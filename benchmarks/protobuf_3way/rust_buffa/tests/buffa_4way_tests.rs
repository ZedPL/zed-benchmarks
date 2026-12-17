#![forbid(unsafe_code)]

use std::hint::black_box;

use buffa::{LazyMessageView, Message, MessageView, SizeCache, ViewEncode};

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
use bench_buffa::harness::{
    alloc_reset_and_start, alloc_stop, bench_workload, dump_one, verify_slice, PmuCounter,
};
use bench_buffa::pb3way::{
    DeepNestedTree, DeepNestedTreeLazyView, DeepNestedTreeView, MapAndStrings,
    MapAndStringsLazyView, MapAndStringsView, PackedVarints, PackedVarintsLazyView,
    PackedVarintsView, TelemetryFlat, TelemetryFlatLazyView, TelemetryFlatView, WideSelectiveRoute,
    WideSelectiveRouteLazyView, WideSelectiveRouteView,
};

#[allow(clippy::too_many_arguments)]
fn assert_workload_parity<'a, M, V, L>(
    name: &str,
    expected_wire_len: usize,
    expected_chk: i64,
    sd: &'a StaticData,
    build_owned: fn() -> M,
    build_view: fn(&'a StaticData) -> V,
    chk_owned: fn(&M) -> i64,
    chk_view: fn(&V) -> i64,
    chk_lazy: fn(&L) -> i64,
) where
    M: Message,
    V: ViewEncode<'a>,
    L: LazyMessageView<'a>,
{
    let owned = build_owned();
    assert_eq!(chk_owned(&owned), expected_chk, "{name} owned chk");
    let mut wire_owned = Vec::new();
    owned.encode(&mut wire_owned);
    assert_eq!(wire_owned.len(), expected_wire_len, "{name} owned len");

    let view = build_view(sd);
    assert_eq!(chk_view(&view), expected_chk, "{name} view chk");
    let mut wire_view = Vec::new();
    let mut cache = SizeCache::new();
    view.encode_with_cache(&mut cache, &mut wire_view);
    assert_eq!(wire_view.len(), expected_wire_len, "{name} view len");

    let wire_ref: &'a [u8] = Box::leak(wire_owned.into_boxed_slice());
    assert!(
        verify_slice::<M, V, L>(name, wire_ref, build_owned, chk_owned, chk_view, chk_lazy),
        "{name} verify_slice failed"
    );
    let view_ref: &'a [u8] = Box::leak(wire_view.into_boxed_slice());
    assert!(
        verify_slice::<M, V, L>(name, view_ref, build_owned, chk_owned, chk_view, chk_lazy),
        "{name} verify_slice(view wire) failed"
    );
}

#[test]
fn all_five_workloads_exact_wire_and_checksum_parity() {
    let sd = StaticData::default();
    assert_workload_parity::<TelemetryFlat, TelemetryFlatView<'_>, TelemetryFlatLazyView<'_>>(
        "telemetry_flat",
        129,
        1_858_438_902,
        &sd,
        build_telemetry_owned,
        build_telemetry_view,
        chk_telemetry_owned,
        chk_telemetry_view,
        chk_telemetry_lazy,
    );
    assert_workload_parity::<PackedVarints, PackedVarintsView<'_>, PackedVarintsLazyView<'_>>(
        "packed_varints",
        2509,
        2_029_532_451,
        &sd,
        build_packed_owned,
        build_packed_view,
        chk_packed_owned,
        chk_packed_view,
        chk_packed_lazy,
    );
    assert_workload_parity::<DeepNestedTree, DeepNestedTreeView<'_>, DeepNestedTreeLazyView<'_>>(
        "deep_nested_tree",
        394,
        2_118_477_131,
        &sd,
        build_tree_owned,
        build_tree_view,
        chk_tree_owned,
        chk_tree_view,
        chk_tree_lazy,
    );
    assert_workload_parity::<
        WideSelectiveRoute,
        WideSelectiveRouteView<'_>,
        WideSelectiveRouteLazyView<'_>,
    >(
        "wide_selective_route",
        420,
        1_724_868_095,
        &sd,
        build_wide_owned,
        build_wide_view,
        chk_wide_owned,
        chk_wide_view,
        chk_wide_lazy,
    );
    assert_workload_parity::<MapAndStrings, MapAndStringsView<'_>, MapAndStringsLazyView<'_>>(
        "map_and_strings",
        404,
        553_560_104,
        &sd,
        build_map_owned,
        build_map_view,
        chk_map_owned,
        chk_map_view,
        chk_map_lazy,
    );
}

#[test]
fn dump_and_fail_closed_negative_controls() {
    let tmp = std::env::temp_dir().join("buffa_4way_test_wire");
    let _ = std::fs::create_dir_all(&tmp);
    assert!(dump_one(
        &tmp,
        "telemetry_flat",
        build_telemetry_owned,
        chk_telemetry_owned
    ));
    let raw = std::fs::read(tmp.join("telemetry_flat.bin")).unwrap_or_default();
    assert_eq!(raw.len(), 129);
    let _ = std::fs::remove_dir_all(&tmp);

    // Non-existent output directory fails closed.
    let missing = std::path::Path::new("/nonexistent_buffa_test_dir_xyz/sub");
    assert!(!dump_one(
        missing,
        "telemetry_flat",
        build_telemetry_owned,
        chk_telemetry_owned
    ));

    // Truncated/corrupted wire fails closed on verify_slice.
    let truncated = &[0x08u8, 0x80, 0x80];
    assert!(!verify_slice::<
        TelemetryFlat,
        TelemetryFlatView<'_>,
        TelemetryFlatLazyView<'_>,
    >(
        "telemetry_flat",
        truncated,
        build_telemetry_owned,
        chk_telemetry_owned,
        chk_telemetry_view,
        chk_telemetry_lazy,
    ));

    // Valid empty wire mismatches expected non-empty checksum and fails closed.
    assert!(!verify_slice::<
        TelemetryFlat,
        TelemetryFlatView<'_>,
        TelemetryFlatLazyView<'_>,
    >(
        "telemetry_flat",
        &[],
        build_telemetry_owned,
        chk_telemetry_owned,
        chk_telemetry_view,
        chk_telemetry_lazy,
    ));

    // RootKind::KindId variant parity across owned, view, and lazy checksums.
    let mut alt_tree = DeepNestedTree {
        tree_id: 77,
        root_kind: Some(
            bench_buffa::pb3way::__buffa::oneof::deep_nested_tree::RootKind::KindId(99),
        ),
        ..Default::default()
    };
    let mut alt_wire = Vec::new();
    alt_tree.encode(&mut alt_wire);
    let alt_owned = chk_tree_owned(&alt_tree);
    if let Ok(v) = DeepNestedTreeView::decode_view(&alt_wire) {
        assert_eq!(chk_tree_view(&v), alt_owned);
    }
    if let Ok(lv) = DeepNestedTreeLazyView::decode_lazy(&alt_wire) {
        assert_eq!(chk_tree_lazy(&lv), alt_owned);
    }
    alt_tree.root_kind = None;
    let _ = chk_tree_owned(&alt_tree);

    // Corrupted lazy nested submessages at L2, L3, L4, L5 return sentinel -1 (fail-closed).
    let bad_l2: &[u8] = &[0x12, 0x02, 0x08, 0x80];
    let bad_l3: &[u8] = &[0x12, 0x04, 0x12, 0x02, 0x08, 0x80];
    let bad_l4: &[u8] = &[0x12, 0x06, 0x12, 0x04, 0x12, 0x02, 0x08, 0x80];
    let bad_l5: &[u8] = &[0x12, 0x08, 0x12, 0x06, 0x12, 0x04, 0x12, 0x02, 0x08, 0x80];
    for bad in [bad_l2, bad_l3, bad_l4, bad_l5] {
        if let Ok(lv) = DeepNestedTreeLazyView::decode_lazy(bad) {
            assert_eq!(chk_tree_lazy(&lv), -1);
        }
    }
}

#[test]
fn harness_smoke_and_pmu_linear_1x_to_8x_scaling() {
    let sd = StaticData::new();
    let inactive = PmuCounter::disabled();
    assert!(!inactive.is_active());
    inactive.start();
    assert_eq!(inactive.stop(), 0);
    drop(inactive);

    let pmu = PmuCounter::default();
    bench_workload::<TelemetryFlat, TelemetryFlatView<'_>, TelemetryFlatLazyView<'_>>(
        "telemetry_flat",
        &sd,
        build_telemetry_owned,
        build_telemetry_view,
        chk_telemetry_owned,
        chk_telemetry_view,
        chk_telemetry_lazy,
        4,
        &pmu,
    );

    // Verify CountingAlloc tracks alloc, alloc_zeroed, and realloc accurately.
    alloc_reset_and_start();
    let mut v: Vec<u64> = Vec::with_capacity(64);
    v.push(black_box(42));
    v.resize(256, 7);
    let z: Vec<u8> = vec![0u8; 4096];
    let (allocs, bytes) = alloc_stop();
    black_box((v, z));
    assert!(allocs >= 1 && bytes >= 512);

    // 1x -> 8x linear scaling check on PackedVarints decode (N = 128 vs 1024).
    let make_packed_wire = |n: usize| -> Vec<u8> {
        let mut msg = PackedVarints {
            batch_id: 7,
            ..Default::default()
        };
        for i in 0..n {
            msg.deltas.push(((i as i64) * 37) - 500);
            msg.samples.push((i as u32) * 13 + 1);
        }
        let mut out = Vec::new();
        msg.encode(&mut out);
        out
    };
    let w1 = make_packed_wire(128);
    let w8 = make_packed_wire(1024);

    if pmu.is_active() {
        let measure = |wire: &[u8]| -> u64 {
            let mut acc = 0i64;
            pmu.start();
            for _ in 0..200 {
                if let Ok(v) = PackedVarintsView::decode_view(black_box(wire)) {
                    acc = acc.wrapping_add(chk_packed_view(&v));
                }
            }
            let insns = pmu.stop();
            black_box(acc);
            insns
        };
        let insns_1x = measure(&w1);
        let insns_8x = measure(&w8);
        let ratio = insns_8x as f64 / insns_1x.max(1) as f64;
        assert!(
            (4.0..=12.0).contains(&ratio),
            "expected linear 1x->8x scaling in [4.0, 12.0], got {ratio:.2}x ({insns_1x} -> {insns_8x})"
        );

        // Negative control: intentional O(N^2) work must exceed the linear 12x bound.
        let quad = |n: usize| -> u64 {
            let mut s = 0u64;
            pmu.start();
            for i in 0..n {
                for j in 0..n {
                    s = s.wrapping_add(black_box((i ^ j) as u64));
                }
            }
            let insns = pmu.stop();
            black_box(s);
            insns
        };
        let q_ratio = quad(256) as f64 / quad(32).max(1) as f64;
        assert!(
            q_ratio > 20.0,
            "negative control failed: expected >20x quadratic blowup, got {q_ratio:.2}x"
        );
    }
}
