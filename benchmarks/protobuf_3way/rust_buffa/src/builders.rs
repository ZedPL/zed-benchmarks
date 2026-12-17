use buffa::foldhash::HashMapExt;

use crate::harness::{make_blob, map_key};
use crate::pb3way::__buffa::oneof as owned_oneof;
use crate::pb3way::__buffa::view::oneof as view_oneof;
use crate::pb3way::{
    DeepNestedTree, DeepNestedTreeView, MapAndStrings, MapAndStringsView, PackedVarints,
    PackedVarintsView, TelemetryFlat, TelemetryFlatView, TreeNodeL2, TreeNodeL2View, TreeNodeL3,
    TreeNodeL3View, TreeNodeL4, TreeNodeL4View, TreeNodeL5, TreeNodeL5View, WideSelectiveRoute,
    WideSelectiveRouteView,
};

pub struct StaticData {
    pub auth_token: Vec<u8>,
    pub extra_blob: Vec<u8>,
    pub raw_blob: Vec<u8>,
    pub map_keys: Vec<String>,
    pub deltas: Vec<i64>,
    pub samples: Vec<u32>,
    pub metrics: Vec<i64>,
}

impl StaticData {
    pub fn new() -> Self {
        let mut deltas = Vec::with_capacity(512);
        for i in 0..512i64 {
            let d = if i % 4 == 0 {
                i * 3 + 1
            } else if i % 4 == 1 {
                i * 97 + 128
            } else if i % 4 == 2 {
                i * 4099 + 16384
            } else {
                (i % 120) + 1
            };
            deltas.push(d);
        }
        let samples = (0..512u32).map(|i| ((i * 131 + 17) % 65521) + 1).collect();
        let metrics = (0..32i64).map(|i| (i + 1) * 37).collect();
        let map_keys = (0..12).map(map_key).collect();
        Self {
            auth_token: make_blob(32, 19, 7),
            extra_blob: make_blob(64, 29, 13),
            raw_blob: make_blob(96, 41, 5),
            map_keys,
            deltas,
            samples,
            metrics,
        }
    }
}

impl Default for StaticData {
    fn default() -> Self {
        Self::new()
    }
}

// ---- Owned message builders ----

pub fn build_telemetry_owned() -> TelemetryFlat {
    TelemetryFlat {
        timestamp_ns: 1_734_400_000_123_456_789,
        seq_id: 987_654_321,
        vehicle_id: 4207,
        lat_microdeg: 40_301_234,
        lon_microdeg: -111_748_912,
        alt_mm: 1_384_500,
        status_flags: 0x0A55_F00D,
        crc_seed: 0x1357_9BDF,
        sensor_mask: 0x0123_4567_89AB_CDEF,
        speed_mps: 25.5,
        heading_deg: 180.25,
        accel_x: -1.25,
        accel_y: 0.5,
        gnss_fix: true,
        emergency_brake: false,
        frame_id: "lidar_front_center_01".to_owned(),
        firmware_ver: "v4.12.8-rc2".to_owned(),
        ..Default::default()
    }
}

pub fn build_packed_owned() -> PackedVarints {
    let mut deltas = Vec::with_capacity(512);
    for i in 0..512i64 {
        let d = if i % 4 == 0 {
            i * 3 + 1
        } else if i % 4 == 1 {
            i * 97 + 128
        } else if i % 4 == 2 {
            i * 4099 + 16384
        } else {
            (i % 120) + 1
        };
        deltas.push(d);
    }
    let mut samples = Vec::with_capacity(512);
    for i in 0..512u32 {
        samples.push(((i * 131 + 17) % 65521) + 1);
    }
    PackedVarints {
        deltas,
        samples,
        batch_id: 77001,
        ..Default::default()
    }
}

pub fn build_tree_owned() -> DeepNestedTree {
    let mut branches = Vec::with_capacity(2);
    for b in 0..2u32 {
        let mut l3s = Vec::with_capacity(2);
        for c in 0..2u32 {
            let mut l4s = Vec::with_capacity(2);
            for d in 0..2u32 {
                let mut l5s = Vec::with_capacity(2);
                for e in 0..2u32 {
                    let lid = 500 + b * 8 + c * 4 + d * 2 + e;
                    let w = (50 + b * 8 + c * 4 + d * 2) as i64;
                    l5s.push(TreeNodeL5 {
                        id: lid,
                        weight: if e == 0 { -w } else { w },
                        payload: Some(if e == 0 {
                            owned_oneof::tree_node_l5::Payload::Num(10000 + lid as i64)
                        } else {
                            owned_oneof::tree_node_l5::Payload::Tag("leaf_node".to_owned())
                        }),
                        ..Default::default()
                    });
                }
                l4s.push(TreeNodeL4 {
                    id: 400 + b * 4 + c * 2 + d,
                    children: l5s,
                    meta: Some(if d == 0 {
                        owned_oneof::tree_node_l4::Meta::Code(700 + b * 4 + c * 2 + d)
                    } else {
                        owned_oneof::tree_node_l4::Meta::Score(12.5)
                    }),
                    ..Default::default()
                });
            }
            l3s.push(TreeNodeL3 {
                id: 300 + b * 2 + c,
                children: l4s,
                meta: Some(if c == 0 {
                    owned_oneof::tree_node_l3::Meta::Delta(-(1000 + (b as i64) * 17 + c as i64))
                } else {
                    owned_oneof::tree_node_l3::Meta::Active(true)
                }),
                ..Default::default()
            });
        }
        branches.push(TreeNodeL2 {
            id: 200 + b,
            children: l3s,
            meta: Some(if b == 0 {
                owned_oneof::tree_node_l2::Meta::Hash(0x2468_ACE0)
            } else {
                owned_oneof::tree_node_l2::Meta::Label("branch_right".to_owned())
            }),
            ..Default::default()
        });
    }
    DeepNestedTree {
        tree_id: 550055,
        branches,
        root_kind: Some(owned_oneof::deep_nested_tree::RootKind::KindName(
            "scene_graph_v5".to_owned(),
        )),
        ..Default::default()
    }
}

pub fn build_wide_owned() -> WideSelectiveRoute {
    let mut metrics = Vec::with_capacity(32);
    for i in 0..32i64 {
        metrics.push((i + 1) * 37);
    }
    WideSelectiveRoute {
        route_id: 90_012_345,
        tenant: "acme-automotive-fleet".to_owned(),
        region: "us-west-2-edge".to_owned(),
        created_ns: 1_734_400_099_000_000,
        trace_hi: 112_233_445_566,
        trace_lo: 665_544_332_211,
        skew_us: -425,
        ipv4_src: 0x0A00_0102,
        ipv4_dst: 0x0A00_0205,
        session_key: 0x1122_3344_5566_7788,
        cpu_load: 0.75,
        mem_load: 0.5,
        net_mbps: 125.5,
        tls_enabled: true,
        retry_allowed: true,
        user_agent: "zed-edge-router/3.4 (linux-x86_64)".to_owned(),
        auth_token: make_blob(32, 19, 7),
        metrics,
        path_prefix: "/v2/telemetry/ingest/batch".to_owned(),
        host_header: "ingest.edge.example.internal".to_owned(),
        bytes_in: 81920,
        bytes_out: 4096,
        latency_budget_us: 1500,
        extra_blob: make_blob(64, 29, 13),
        priority: 7,
        cluster_tag: "prod-west-shard-04".to_owned(),
        ..Default::default()
    }
}

pub fn build_map_owned() -> MapAndStrings {
    let mut counters = buffa::__private::HashMap::with_capacity(12);
    for i in 0..12usize {
        counters.insert(map_key(i), 100 + (i as i64) * 103);
    }
    MapAndStrings {
        doc_id: 884422,
        counters,
        title: "Autonomous Fleet Sensor Fusion Report".to_owned(),
        summary: "High-frequency telemetry digest covering lidar, radar, and IMU fusion frames."
            .to_owned(),
        tags: vec![
            "telemetry".to_owned(),
            "protobuf".to_owned(),
            "zero-alloc".to_owned(),
            "embedded".to_owned(),
            "automotive".to_owned(),
            "realtime".to_owned(),
        ],
        raw_blob: make_blob(96, 41, 5),
        ..Default::default()
    }
}

// ---- Borrowed View builders ----

pub fn build_telemetry_view<'a>(_sd: &'a StaticData) -> TelemetryFlatView<'a> {
    TelemetryFlatView {
        timestamp_ns: 1_734_400_000_123_456_789,
        seq_id: 987_654_321,
        vehicle_id: 4207,
        lat_microdeg: 40_301_234,
        lon_microdeg: -111_748_912,
        alt_mm: 1_384_500,
        status_flags: 0x0A55_F00D,
        crc_seed: 0x1357_9BDF,
        sensor_mask: 0x0123_4567_89AB_CDEF,
        speed_mps: 25.5,
        heading_deg: 180.25,
        accel_x: -1.25,
        accel_y: 0.5,
        gnss_fix: true,
        emergency_brake: false,
        frame_id: "lidar_front_center_01",
        firmware_ver: "v4.12.8-rc2",
        ..Default::default()
    }
}

pub fn build_packed_view<'a>(sd: &'a StaticData) -> PackedVarintsView<'a> {
    PackedVarintsView {
        deltas: buffa::RepeatedView::new(sd.deltas.clone()),
        samples: buffa::RepeatedView::new(sd.samples.clone()),
        batch_id: 77001,
        ..Default::default()
    }
}

pub fn build_tree_view<'a>(_sd: &'a StaticData) -> DeepNestedTreeView<'a> {
    let mut branches = Vec::with_capacity(2);
    for b in 0..2u32 {
        let mut l3s = Vec::with_capacity(2);
        for c in 0..2u32 {
            let mut l4s = Vec::with_capacity(2);
            for d in 0..2u32 {
                let mut l5s = Vec::with_capacity(2);
                for e in 0..2u32 {
                    let lid = 500 + b * 8 + c * 4 + d * 2 + e;
                    let w = (50 + b * 8 + c * 4 + d * 2) as i64;
                    l5s.push(TreeNodeL5View {
                        id: lid,
                        weight: if e == 0 { -w } else { w },
                        payload: Some(if e == 0 {
                            view_oneof::tree_node_l5::Payload::Num(10000 + lid as i64)
                        } else {
                            view_oneof::tree_node_l5::Payload::Tag("leaf_node")
                        }),
                        ..Default::default()
                    });
                }
                l4s.push(TreeNodeL4View {
                    id: 400 + b * 4 + c * 2 + d,
                    children: buffa::RepeatedView::new(l5s),
                    meta: Some(if d == 0 {
                        view_oneof::tree_node_l4::Meta::Code(700 + b * 4 + c * 2 + d)
                    } else {
                        view_oneof::tree_node_l4::Meta::Score(12.5)
                    }),
                    ..Default::default()
                });
            }
            l3s.push(TreeNodeL3View {
                id: 300 + b * 2 + c,
                children: buffa::RepeatedView::new(l4s),
                meta: Some(if c == 0 {
                    view_oneof::tree_node_l3::Meta::Delta(-(1000 + (b as i64) * 17 + c as i64))
                } else {
                    view_oneof::tree_node_l3::Meta::Active(true)
                }),
                ..Default::default()
            });
        }
        branches.push(TreeNodeL2View {
            id: 200 + b,
            children: buffa::RepeatedView::new(l3s),
            meta: Some(if b == 0 {
                view_oneof::tree_node_l2::Meta::Hash(0x2468_ACE0)
            } else {
                view_oneof::tree_node_l2::Meta::Label("branch_right")
            }),
            ..Default::default()
        });
    }
    DeepNestedTreeView {
        tree_id: 550055,
        branches: buffa::RepeatedView::new(branches),
        root_kind: Some(view_oneof::deep_nested_tree::RootKind::KindName(
            "scene_graph_v5",
        )),
        ..Default::default()
    }
}

pub fn build_wide_view<'a>(sd: &'a StaticData) -> WideSelectiveRouteView<'a> {
    WideSelectiveRouteView {
        route_id: 90_012_345,
        tenant: "acme-automotive-fleet",
        region: "us-west-2-edge",
        created_ns: 1_734_400_099_000_000,
        trace_hi: 112_233_445_566,
        trace_lo: 665_544_332_211,
        skew_us: -425,
        ipv4_src: 0x0A00_0102,
        ipv4_dst: 0x0A00_0205,
        session_key: 0x1122_3344_5566_7788,
        cpu_load: 0.75,
        mem_load: 0.5,
        net_mbps: 125.5,
        tls_enabled: true,
        retry_allowed: true,
        user_agent: "zed-edge-router/3.4 (linux-x86_64)",
        auth_token: &sd.auth_token,
        metrics: buffa::RepeatedView::new(sd.metrics.clone()),
        path_prefix: "/v2/telemetry/ingest/batch",
        host_header: "ingest.edge.example.internal",
        bytes_in: 81920,
        bytes_out: 4096,
        latency_budget_us: 1500,
        extra_blob: &sd.extra_blob,
        priority: 7,
        cluster_tag: "prod-west-shard-04",
        ..Default::default()
    }
}

pub fn build_map_view<'a>(sd: &'a StaticData) -> MapAndStringsView<'a> {
    let entries: Vec<(&'a str, i64)> = sd
        .map_keys
        .iter()
        .enumerate()
        .map(|(i, k)| (k.as_str(), 100 + (i as i64) * 103))
        .collect();
    MapAndStringsView {
        doc_id: 884422,
        counters: buffa::MapView::new(entries),
        title: "Autonomous Fleet Sensor Fusion Report",
        summary: "High-frequency telemetry digest covering lidar, radar, and IMU fusion frames.",
        tags: buffa::RepeatedView::new(vec![
            "telemetry",
            "protobuf",
            "zero-alloc",
            "embedded",
            "automotive",
            "realtime",
        ]),
        raw_blob: &sd.raw_blob,
        ..Default::default()
    }
}
