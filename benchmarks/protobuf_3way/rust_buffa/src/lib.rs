//! Four-way Protobuf benchmark crate for `anthropics/buffa` (`owned`, `view`, `lazy`).

/// Generated Proto3 types, borrowed views, and lazy views for `schema/bench.proto`.
#[allow(dead_code, unused_imports, missing_docs, clippy::all)]
pub mod pb3way {
    include!(concat!(env!("OUT_DIR"), "/pb3way.mod.rs"));
}

/// Deterministic fixture builders for all 5 Proto3 workloads.
pub mod builders;
/// Shared 31-bit Mersenne-prime checksums across owned, view, and lazy representations.
pub mod checksums;
/// Core-0 Hardware PMU counter, global heap-allocation tracker, and benchmark harness.
pub mod harness;
/// Linux hardware PMU retired-instruction counter and global heap-allocation tracker.
pub mod pmu;
