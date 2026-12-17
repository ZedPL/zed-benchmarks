use crate::harness::{chk_hash_bytes, chk_mix, chk_mix_double, chk_mix_u64, CHK_MOD};
use crate::pb3way::__buffa::oneof as owned_oneof;
use crate::pb3way::__buffa::view::oneof as view_oneof;
use crate::pb3way::{
    DeepNestedTree, DeepNestedTreeLazyView, DeepNestedTreeView, MapAndStrings,
    MapAndStringsLazyView, MapAndStringsView, PackedVarints, PackedVarintsLazyView,
    PackedVarintsView, TelemetryFlat, TelemetryFlatLazyView, TelemetryFlatView, TreeNodeL2LazyView,
    TreeNodeL3LazyView, TreeNodeL4LazyView, TreeNodeL5LazyView, WideSelectiveRoute,
    WideSelectiveRouteLazyView, WideSelectiveRouteView,
};

// ---- Owned / View / Lazy Checksums ----

pub fn chk_telemetry_owned(m: &TelemetryFlat) -> i64 {
    chk_telemetry_fields(
        m.timestamp_ns,
        m.seq_id,
        m.vehicle_id,
        m.lat_microdeg,
        m.lon_microdeg,
        m.alt_mm,
        m.status_flags,
        m.crc_seed,
        m.sensor_mask,
        m.speed_mps,
        m.heading_deg,
        m.accel_x,
        m.accel_y,
        m.gnss_fix,
        m.emergency_brake,
        m.frame_id.as_bytes(),
        m.firmware_ver.as_bytes(),
    )
}

pub fn chk_telemetry_view(m: &TelemetryFlatView<'_>) -> i64 {
    chk_telemetry_fields(
        m.timestamp_ns,
        m.seq_id,
        m.vehicle_id,
        m.lat_microdeg,
        m.lon_microdeg,
        m.alt_mm,
        m.status_flags,
        m.crc_seed,
        m.sensor_mask,
        m.speed_mps,
        m.heading_deg,
        m.accel_x,
        m.accel_y,
        m.gnss_fix,
        m.emergency_brake,
        m.frame_id.as_bytes(),
        m.firmware_ver.as_bytes(),
    )
}

pub fn chk_telemetry_lazy(m: &TelemetryFlatLazyView<'_>) -> i64 {
    chk_telemetry_fields(
        m.timestamp_ns,
        m.seq_id,
        m.vehicle_id,
        m.lat_microdeg,
        m.lon_microdeg,
        m.alt_mm,
        m.status_flags,
        m.crc_seed,
        m.sensor_mask,
        m.speed_mps,
        m.heading_deg,
        m.accel_x,
        m.accel_y,
        m.gnss_fix,
        m.emergency_brake,
        m.frame_id.as_bytes(),
        m.firmware_ver.as_bytes(),
    )
}

#[allow(clippy::too_many_arguments)]
#[inline]
fn chk_telemetry_fields(
    timestamp_ns: u64,
    seq_id: i64,
    vehicle_id: u32,
    lat: i64,
    lon: i64,
    alt: i64,
    status_flags: u32,
    crc_seed: u32,
    sensor_mask: u64,
    speed_mps: f64,
    heading_deg: f64,
    accel_x: f64,
    accel_y: f64,
    gnss_fix: bool,
    emergency_brake: bool,
    frame_id: &[u8],
    firmware_ver: &[u8],
) -> i64 {
    let mut h = 0;
    h = chk_mix_u64(h, timestamp_ns);
    h = chk_mix(h, seq_id);
    h = chk_mix(h, vehicle_id as i64);
    h = chk_mix(h, lat);
    h = chk_mix(h, lon);
    h = chk_mix(h, alt);
    h = chk_mix(h, status_flags as i64);
    h = chk_mix(h, crc_seed as i64);
    h = chk_mix_u64(h, sensor_mask);
    h = chk_mix_double(h, speed_mps);
    h = chk_mix_double(h, heading_deg);
    h = chk_mix_double(h, accel_x);
    h = chk_mix_double(h, accel_y);
    h = chk_mix(h, i64::from(gnss_fix));
    h = chk_mix(h, i64::from(emergency_brake));
    h = chk_mix(h, chk_hash_bytes(frame_id));
    chk_mix(h, chk_hash_bytes(firmware_ver))
}

pub fn chk_packed_owned(m: &PackedVarints) -> i64 {
    chk_packed_slices(m.batch_id, &m.deltas, &m.samples)
}

pub fn chk_packed_view(m: &PackedVarintsView<'_>) -> i64 {
    chk_packed_slices(m.batch_id, &m.deltas, &m.samples)
}

pub fn chk_packed_lazy(m: &PackedVarintsLazyView<'_>) -> i64 {
    chk_packed_slices(m.batch_id, &m.deltas, &m.samples)
}

#[inline]
fn chk_packed_slices(batch_id: u64, deltas: &[i64], samples: &[u32]) -> i64 {
    let mut h = chk_mix_u64(0, batch_id);
    let dsum: i64 = deltas.iter().copied().sum();
    let ssum: i64 = samples.iter().map(|&s| s as i64).sum();
    h = chk_mix(h, deltas.len() as i64);
    h = chk_mix(h, dsum);
    h = chk_mix(h, samples.len() as i64);
    chk_mix(h, ssum)
}

pub fn chk_wide_owned(m: &WideSelectiveRoute) -> i64 {
    chk_wide_fields(m.route_id, m.priority, &m.metrics)
}

pub fn chk_wide_view(m: &WideSelectiveRouteView<'_>) -> i64 {
    chk_wide_fields(m.route_id, m.priority, &m.metrics)
}

pub fn chk_wide_lazy(m: &WideSelectiveRouteLazyView<'_>) -> i64 {
    chk_wide_fields(m.route_id, m.priority, &m.metrics)
}

#[inline]
fn chk_wide_fields(route_id: u64, priority: u32, metrics: &[i64]) -> i64 {
    let sum: i64 = metrics.iter().copied().sum();
    let mut h = chk_mix_u64(0, route_id);
    h = chk_mix(h, priority as i64);
    chk_mix(h, sum)
}

pub fn chk_map_owned(m: &MapAndStrings) -> i64 {
    let mut h = chk_mix_u64(0, m.doc_id);
    let mut map_sum: i64 = 0;
    let mut map_cnt: i64 = 0;
    for (k, &v) in &m.counters {
        map_sum = (map_sum + chk_mix(chk_hash_bytes(k.as_bytes()), v)) % CHK_MOD;
        map_cnt += 1;
    }
    h = chk_mix(h, map_cnt);
    h = chk_mix(h, map_sum);
    h = chk_mix(h, chk_hash_bytes(m.title.as_bytes()));
    h = chk_mix(h, chk_hash_bytes(m.summary.as_bytes()));
    h = chk_mix(h, m.tags.len() as i64);
    for t in &m.tags {
        h = chk_mix(h, chk_hash_bytes(t.as_bytes()));
    }
    chk_mix(h, chk_hash_bytes(&m.raw_blob))
}

pub fn chk_map_view(m: &MapAndStringsView<'_>) -> i64 {
    chk_map_borrowed(
        m.doc_id,
        m.counters.iter(),
        m.title,
        m.summary,
        &m.tags,
        m.raw_blob,
    )
}

pub fn chk_map_lazy(m: &MapAndStringsLazyView<'_>) -> i64 {
    chk_map_borrowed(
        m.doc_id,
        m.counters.iter(),
        m.title,
        m.summary,
        &m.tags,
        m.raw_blob,
    )
}

#[inline]
fn chk_map_borrowed(
    doc_id: u64,
    counters: std::slice::Iter<'_, (&str, i64)>,
    title: &str,
    summary: &str,
    tags: &[&str],
    raw_blob: &[u8],
) -> i64 {
    let mut h = chk_mix_u64(0, doc_id);
    let mut map_sum: i64 = 0;
    let mut map_cnt: i64 = 0;
    for &(k, v) in counters {
        map_sum = (map_sum + chk_mix(chk_hash_bytes(k.as_bytes()), v)) % CHK_MOD;
        map_cnt += 1;
    }
    h = chk_mix(h, map_cnt);
    h = chk_mix(h, map_sum);
    h = chk_mix(h, chk_hash_bytes(title.as_bytes()));
    h = chk_mix(h, chk_hash_bytes(summary.as_bytes()));
    h = chk_mix(h, tags.len() as i64);
    for &t in tags {
        h = chk_mix(h, chk_hash_bytes(t.as_bytes()));
    }
    chk_mix(h, chk_hash_bytes(raw_blob))
}

pub fn chk_tree_owned(m: &DeepNestedTree) -> i64 {
    let mut h = chk_mix_u64(0, m.tree_id);
    if let Some(ref rk) = m.root_kind {
        match rk {
            owned_oneof::deep_nested_tree::RootKind::KindId(v) => h = chk_mix(h, *v as i64),
            owned_oneof::deep_nested_tree::RootKind::KindName(s) => {
                h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
            }
        }
    }
    for l2 in &m.branches {
        h = chk_mix(h, l2.id as i64);
        if let Some(ref meta) = l2.meta {
            match meta {
                owned_oneof::tree_node_l2::Meta::Hash(v) => h = chk_mix(h, *v as i64),
                owned_oneof::tree_node_l2::Meta::Label(s) => {
                    h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
                }
            }
        }
        for l3 in &l2.children {
            h = chk_mix(h, l3.id as i64);
            if let Some(ref meta) = l3.meta {
                match meta {
                    owned_oneof::tree_node_l3::Meta::Delta(v) => h = chk_mix(h, *v),
                    owned_oneof::tree_node_l3::Meta::Active(v) => h = chk_mix(h, i64::from(*v)),
                }
            }
            for l4 in &l3.children {
                h = chk_mix(h, l4.id as i64);
                if let Some(ref meta) = l4.meta {
                    match meta {
                        owned_oneof::tree_node_l4::Meta::Code(v) => h = chk_mix(h, *v as i64),
                        owned_oneof::tree_node_l4::Meta::Score(v) => h = chk_mix_double(h, *v),
                    }
                }
                for l5 in &l4.children {
                    h = chk_mix(h, l5.id as i64);
                    h = chk_mix(h, l5.weight);
                    if let Some(ref p) = l5.payload {
                        match p {
                            owned_oneof::tree_node_l5::Payload::Num(v) => h = chk_mix(h, *v),
                            owned_oneof::tree_node_l5::Payload::Tag(s) => {
                                h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
                            }
                        }
                    }
                }
            }
        }
    }
    h
}

pub fn chk_tree_view(m: &DeepNestedTreeView<'_>) -> i64 {
    let mut h = chk_mix_u64(0, m.tree_id);
    if let Some(ref rk) = m.root_kind {
        match rk {
            view_oneof::deep_nested_tree::RootKind::KindId(v) => h = chk_mix(h, *v as i64),
            view_oneof::deep_nested_tree::RootKind::KindName(s) => {
                h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
            }
        }
    }
    for l2 in m.branches.iter() {
        h = chk_mix(h, l2.id as i64);
        if let Some(ref meta) = l2.meta {
            match meta {
                view_oneof::tree_node_l2::Meta::Hash(v) => h = chk_mix(h, *v as i64),
                view_oneof::tree_node_l2::Meta::Label(s) => {
                    h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
                }
            }
        }
        for l3 in l2.children.iter() {
            h = chk_mix(h, l3.id as i64);
            if let Some(ref meta) = l3.meta {
                match meta {
                    view_oneof::tree_node_l3::Meta::Delta(v) => h = chk_mix(h, *v),
                    view_oneof::tree_node_l3::Meta::Active(v) => h = chk_mix(h, i64::from(*v)),
                }
            }
            for l4 in l3.children.iter() {
                h = chk_mix(h, l4.id as i64);
                if let Some(ref meta) = l4.meta {
                    match meta {
                        view_oneof::tree_node_l4::Meta::Code(v) => h = chk_mix(h, *v as i64),
                        view_oneof::tree_node_l4::Meta::Score(v) => h = chk_mix_double(h, *v),
                    }
                }
                for l5 in l4.children.iter() {
                    h = chk_mix(h, l5.id as i64);
                    h = chk_mix(h, l5.weight);
                    if let Some(ref p) = l5.payload {
                        match p {
                            view_oneof::tree_node_l5::Payload::Num(v) => h = chk_mix(h, *v),
                            view_oneof::tree_node_l5::Payload::Tag(s) => {
                                h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
                            }
                        }
                    }
                }
            }
        }
    }
    h
}

pub fn chk_tree_lazy(m: &DeepNestedTreeLazyView<'_>) -> i64 {
    let mut h = chk_mix_u64(0, m.tree_id);
    if let Some(ref rk) = m.root_kind {
        match rk {
            view_oneof::deep_nested_tree::RootKind::KindId(v) => h = chk_mix(h, *v as i64),
            view_oneof::deep_nested_tree::RootKind::KindName(s) => {
                h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
            }
        }
    }
    for l2_res in m.branches.iter() {
        let Ok(l2): Result<TreeNodeL2LazyView<'_>, _> = l2_res else {
            return -1;
        };
        h = chk_mix(h, l2.id as i64);
        if let Some(ref meta) = l2.meta {
            match meta {
                view_oneof::tree_node_l2::Meta::Hash(v) => h = chk_mix(h, *v as i64),
                view_oneof::tree_node_l2::Meta::Label(s) => {
                    h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
                }
            }
        }
        for l3_res in l2.children.iter() {
            let Ok(l3): Result<TreeNodeL3LazyView<'_>, _> = l3_res else {
                return -1;
            };
            h = chk_mix(h, l3.id as i64);
            if let Some(ref meta) = l3.meta {
                match meta {
                    view_oneof::tree_node_l3::Meta::Delta(v) => h = chk_mix(h, *v),
                    view_oneof::tree_node_l3::Meta::Active(v) => h = chk_mix(h, i64::from(*v)),
                }
            }
            for l4_res in l3.children.iter() {
                let Ok(l4): Result<TreeNodeL4LazyView<'_>, _> = l4_res else {
                    return -1;
                };
                h = chk_mix(h, l4.id as i64);
                if let Some(ref meta) = l4.meta {
                    match meta {
                        view_oneof::tree_node_l4::Meta::Code(v) => h = chk_mix(h, *v as i64),
                        view_oneof::tree_node_l4::Meta::Score(v) => h = chk_mix_double(h, *v),
                    }
                }
                for l5_res in l4.children.iter() {
                    let Ok(l5): Result<TreeNodeL5LazyView<'_>, _> = l5_res else {
                        return -1;
                    };
                    h = chk_mix(h, l5.id as i64);
                    h = chk_mix(h, l5.weight);
                    if let Some(ref p) = l5.payload {
                        match p {
                            view_oneof::tree_node_l5::Payload::Num(v) => h = chk_mix(h, *v),
                            view_oneof::tree_node_l5::Payload::Tag(s) => {
                                h = chk_mix(h, chk_hash_bytes(s.as_bytes()))
                            }
                        }
                    }
                }
            }
        }
    }
    h
}
