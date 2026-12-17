use std::fmt::Display;
use std::fs;
use std::hint::black_box;
use std::path::Path;
use std::process;
use std::time::Instant;

use buffa::{LazyMessageView, Message, MessageView, SizeCache, ViewEncode};

use crate::builders::StaticData;
pub use crate::pmu::{alloc_reset_and_start, alloc_stop, PmuCounter};

// ---- Shared 31-bit Mersenne prime checksums ----

/// Mersenne prime modulus `2^31 - 1` shared across all 4 benchmark implementations.
pub const CHK_MOD: i64 = 2_147_483_647;
const CHK_MUL: i64 = 16_777_619;

/// Mixes a signed 64-bit integer into the running 31-bit Mersenne checksum.
#[inline]
pub fn chk_mix(acc: i64, val: i64) -> i64 {
    let mut v = val % CHK_MOD;
    if v < 0 {
        v += CHK_MOD;
    }
    (acc * CHK_MUL + v + 31) % CHK_MOD
}

/// Mixes an unsigned 64-bit integer (low 32 bits then high 32 bits) into the checksum.
#[inline]
pub fn chk_mix_u64(acc: i64, val: u64) -> i64 {
    let lo = (val & 0xFFFF_FFFF) as i64;
    let hi = ((val >> 32) & 0xFFFF_FFFF) as i64;
    chk_mix(chk_mix(acc, lo), hi)
}

/// Mixes an IEEE-754 `f64` bit pattern into the checksum.
#[inline]
pub fn chk_mix_double(acc: i64, val: f64) -> i64 {
    chk_mix_u64(acc, val.to_bits())
}

/// Computes the shared deterministic byte-slice hash modulo `2^31 - 1`.
#[inline]
pub fn chk_hash_bytes(data: &[u8]) -> i64 {
    let mut h: i64 = 2_166_136_261 % CHK_MOD;
    for &b in data {
        h = (h * CHK_MUL + (b as i64) + 1) % CHK_MOD;
    }
    h
}

/// Generates a deterministic `n`-byte payload using `(i * mul + add) & 0xFF`.
pub fn make_blob(n: usize, mul: u32, add: u32) -> Vec<u8> {
    (0..n)
        .map(|i| (((i as u32).wrapping_mul(mul).wrapping_add(add)) & 0xFF) as u8)
        .collect()
}

/// Formats a zero-padded two-digit map key (`k00`, `k01`, ...).
pub fn map_key(i: usize) -> String {
    format!("k{i:02}")
}

fn decode_or_exit<T, E: Display>(res: Result<T, E>, label: &str) -> T {
    match res {
        Ok(v) => v,
        Err(e) => {
            eprintln!("FATAL: {label}: {e}");
            process::exit(1);
        }
    }
}

// ---- Row formatting, benchmarking, and wire dump/verify ----

/// Prints one tab-separated benchmark result row in the suite's canonical format.
#[allow(clippy::too_many_arguments)]
pub fn print_row(
    impl_name: &str,
    workload: &str,
    op: &str,
    wire_bytes: usize,
    checksum: i64,
    ns_per_op: f64,
    insns_per_op: f64,
    allocs_per_op: f64,
    heap_bytes_per_op: f64,
) {
    let mib_per_sec = (wire_bytes as f64 * 1e9) / (ns_per_op * 1024.0 * 1024.0);
    println!(
        "ROW\t{impl_name}\t{workload}\t{op}\t{wire_bytes}\t{checksum}\
         \t{ns_per_op:.2}\t{mib_per_sec:.2}\t{insns_per_op:.1}\
         \t{allocs_per_op:.2}\t{heap_bytes_per_op:.2}"
    );
}

fn bench_owned_serialize<M: Message>(
    name: &str,
    wlen: usize,
    expected_chk: i64,
    build_owned: fn() -> M,
    out_buf: &mut Vec<u8>,
    iters: usize,
    pmu: &PmuCounter,
) {
    let mut sink: u64 = 0;
    for _ in 0..64 {
        out_buf.clear();
        build_owned().encode(&mut *out_buf);
        sink = sink.wrapping_add(out_buf[0] as u64);
    }
    alloc_reset_and_start();
    pmu.start();
    let t0 = Instant::now();
    for _ in 0..iters {
        out_buf.clear();
        let msg = build_owned();
        black_box(&msg).encode(&mut *out_buf);
        sink = sink.wrapping_add(black_box(out_buf[0]) as u64);
    }
    let elapsed_ns = t0.elapsed().as_nanos() as f64;
    let insns = pmu.stop();
    let (allocs, bytes) = alloc_stop();
    black_box(sink);
    print_row(
        "buffa_owned",
        name,
        "serialize",
        wlen,
        expected_chk,
        elapsed_ns / iters as f64,
        insns as f64 / iters as f64,
        allocs as f64 / iters as f64,
        bytes as f64 / iters as f64,
    );
}

fn bench_view_serialize<'a, V: ViewEncode<'a>>(
    name: &str,
    wlen: usize,
    expected_chk: i64,
    view: &V,
    out_buf: &mut Vec<u8>,
    iters: usize,
    pmu: &PmuCounter,
) {
    let mut cache = SizeCache::new();
    let mut sink: u64 = 0;
    for _ in 0..64 {
        out_buf.clear();
        view.encode_with_cache(&mut cache, &mut *out_buf);
        sink = sink.wrapping_add(out_buf[0] as u64);
    }
    alloc_reset_and_start();
    pmu.start();
    let t0 = Instant::now();
    for _ in 0..iters {
        out_buf.clear();
        black_box(view).encode_with_cache(&mut cache, &mut *out_buf);
        sink = sink.wrapping_add(black_box(out_buf[0]) as u64);
    }
    let elapsed_ns = t0.elapsed().as_nanos() as f64;
    let insns = pmu.stop();
    let (allocs, bytes) = alloc_stop();
    black_box(sink);
    print_row(
        "buffa_view",
        name,
        "serialize",
        wlen,
        expected_chk,
        elapsed_ns / iters as f64,
        insns as f64 / iters as f64,
        allocs as f64 / iters as f64,
        bytes as f64 / iters as f64,
    );
}

#[allow(clippy::too_many_arguments)]
fn bench_decode_loop<'a, T, E: Display>(
    impl_name: &str,
    name: &str,
    wire_slice: &'a [u8],
    expected_chk: i64,
    decode: fn(&'a [u8]) -> Result<T, E>,
    chk: fn(&T) -> i64,
    iters: usize,
    pmu: &PmuCounter,
) {
    let mut last_chk = 0;
    for _ in 0..64 {
        let msg = decode_or_exit(decode(black_box(wire_slice)), impl_name);
        last_chk = chk(&msg);
    }
    assert_eq!(last_chk, expected_chk, "{impl_name} mismatch on {name}");
    alloc_reset_and_start();
    pmu.start();
    let t0 = Instant::now();
    for _ in 0..iters {
        let msg = decode_or_exit(decode(black_box(wire_slice)), impl_name);
        last_chk = black_box(chk(&msg));
    }
    let elapsed_ns = t0.elapsed().as_nanos() as f64;
    let insns = pmu.stop();
    let (allocs, bytes) = alloc_stop();
    print_row(
        impl_name,
        name,
        "deserialize",
        wire_slice.len(),
        last_chk,
        elapsed_ns / iters as f64,
        insns as f64 / iters as f64,
        allocs as f64 / iters as f64,
        bytes as f64 / iters as f64,
    );
}

/// Runs all 5 Buffa benchmark modes (`owned`/`view` serialize + `owned`/`view`/`lazy` decode).
#[allow(clippy::too_many_arguments)]
pub fn bench_workload<'a, M, V, L>(
    name: &str,
    sd: &'a StaticData,
    build_owned: fn() -> M,
    build_view: fn(&'a StaticData) -> V,
    chk_owned: fn(&M) -> i64,
    chk_view: fn(&V) -> i64,
    chk_lazy: fn(&L) -> i64,
    iters: usize,
    pmu: &PmuCounter,
) where
    M: Message,
    V: ViewEncode<'a>,
    L: LazyMessageView<'a>,
{
    let ref_msg = build_owned();
    let expected_chk = chk_owned(&ref_msg);
    let mut wire = Vec::with_capacity(16384);
    ref_msg.encode(&mut wire);
    let wlen = wire.len();
    let wire_slice: &'a [u8] = Box::leak(wire.into_boxed_slice());
    let mut out_buf = Vec::with_capacity(16384);

    bench_owned_serialize(
        name,
        wlen,
        expected_chk,
        build_owned,
        &mut out_buf,
        iters,
        pmu,
    );
    bench_decode_loop(
        "buffa_owned",
        name,
        wire_slice,
        expected_chk,
        M::decode_from_slice,
        chk_owned,
        iters,
        pmu,
    );

    let view = build_view(sd);
    assert_eq!(
        chk_view(&view),
        expected_chk,
        "buffa_view mismatch on {name}"
    );
    bench_view_serialize(name, wlen, expected_chk, &view, &mut out_buf, iters, pmu);
    bench_decode_loop(
        "buffa_view",
        name,
        wire_slice,
        expected_chk,
        V::decode_view,
        chk_view,
        iters,
        pmu,
    );
    bench_decode_loop(
        "buffa_lazy",
        name,
        wire_slice,
        expected_chk,
        L::decode_lazy,
        chk_lazy,
        iters,
        pmu,
    );
}

/// Encodes one workload fixture and writes `<dir>/<name>.bin` for cross-implementation interop.
pub fn dump_one<M: Message>(
    dir: &Path,
    name: &str,
    build_owned: fn() -> M,
    chk: fn(&M) -> i64,
) -> bool {
    let m = build_owned();
    let expected = chk(&m);
    let mut wire = Vec::with_capacity(4096);
    m.encode(&mut wire);
    let path = dir.join(format!("{name}.bin"));
    if let Err(e) = fs::write(&path, &wire) {
        eprintln!("ERROR: cannot write {}: {e}", path.display());
        return false;
    }
    println!("DUMP\tbuffa\t{name}\t{}\t{expected}", wire.len());
    true
}

/// Verifies a raw wire slice against `owned`, `view`, and `lazy` decoders and expected checksum.
pub fn verify_slice<'a, M, V, L>(
    name: &str,
    raw: &'a [u8],
    build_owned: fn() -> M,
    chk_owned: fn(&M) -> i64,
    chk_view: fn(&V) -> i64,
    chk_lazy: fn(&L) -> i64,
) -> bool
where
    M: Message,
    V: MessageView<'a>,
    L: LazyMessageView<'a>,
{
    let expected = chk_owned(&build_owned());
    fn try_chk<'a, T, E: Display>(
        mode: &str,
        name: &str,
        raw: &'a [u8],
        dec: fn(&'a [u8]) -> Result<T, E>,
        chk: fn(&T) -> i64,
    ) -> Option<i64> {
        match dec(raw) {
            Ok(v) => Some(chk(&v)),
            Err(e) => {
                eprintln!("ERROR: buffa {mode} decode failed for {name}: {e}");
                None
            }
        }
    }
    let (Some(got_owned), Some(got_view), Some(got_lazy)) = (
        try_chk("owned", name, raw, M::decode_from_slice, chk_owned),
        try_chk("view", name, raw, V::decode_view, chk_view),
        try_chk("lazy", name, raw, L::decode_lazy, chk_lazy),
    ) else {
        return false;
    };
    let ok = got_owned == expected && got_view == expected && got_lazy == expected;
    println!(
        "VERIFY\tbuffa\t{name}\t{}\t{got_owned}\t{expected}\t{}",
        raw.len(),
        if ok { "PASS" } else { "FAIL" }
    );
    if !ok {
        eprintln!(
            "MISMATCH {name}: owned={got_owned} view={got_view} \
             lazy={got_lazy} expected={expected}"
        );
    }
    ok
}
