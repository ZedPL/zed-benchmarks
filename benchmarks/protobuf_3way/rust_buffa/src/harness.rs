use std::alloc::{GlobalAlloc, Layout, System};
use std::env;
use std::fs;
use std::hint::black_box;
use std::path::Path;
use std::process;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::time::Instant;

use buffa::{LazyMessageView, Message, MessageView, SizeCache, ViewEncode};

use crate::builders::StaticData;

// ---- Exact global heap allocation counter ----

struct CountingAlloc;

static TRACK_ALLOCS: AtomicBool = AtomicBool::new(false);
static ALLOC_COUNT: AtomicU64 = AtomicU64::new(0);
static ALLOC_BYTES: AtomicU64 = AtomicU64::new(0);

#[global_allocator]
static GLOBAL: CountingAlloc = CountingAlloc;

unsafe impl GlobalAlloc for CountingAlloc {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        if TRACK_ALLOCS.load(Ordering::Relaxed) {
            ALLOC_COUNT.fetch_add(1, Ordering::Relaxed);
            ALLOC_BYTES.fetch_add(layout.size() as u64, Ordering::Relaxed);
        }
        unsafe { System.alloc(layout) }
    }

    unsafe fn dealloc(&self, ptr: *mut u8, layout: Layout) {
        unsafe { System.dealloc(ptr, layout) }
    }

    unsafe fn alloc_zeroed(&self, layout: Layout) -> *mut u8 {
        if TRACK_ALLOCS.load(Ordering::Relaxed) {
            ALLOC_COUNT.fetch_add(1, Ordering::Relaxed);
            ALLOC_BYTES.fetch_add(layout.size() as u64, Ordering::Relaxed);
        }
        unsafe { System.alloc_zeroed(layout) }
    }

    unsafe fn realloc(&self, ptr: *mut u8, layout: Layout, new_size: usize) -> *mut u8 {
        if TRACK_ALLOCS.load(Ordering::Relaxed) {
            ALLOC_COUNT.fetch_add(1, Ordering::Relaxed);
            ALLOC_BYTES.fetch_add(new_size as u64, Ordering::Relaxed);
        }
        unsafe { System.realloc(ptr, layout, new_size) }
    }
}

pub fn alloc_reset_and_start() {
    ALLOC_COUNT.store(0, Ordering::Relaxed);
    ALLOC_BYTES.store(0, Ordering::Relaxed);
    TRACK_ALLOCS.store(true, Ordering::Release);
}

pub fn alloc_stop() -> (u64, u64) {
    TRACK_ALLOCS.store(false, Ordering::Release);
    (
        ALLOC_COUNT.load(Ordering::Relaxed),
        ALLOC_BYTES.load(Ordering::Relaxed),
    )
}

// ---- Linux Hardware PMU retired-instruction counter ----

#[repr(C)]
struct PerfEventAttr {
    type_: u32,
    size: u32,
    config: u64,
    sample_period_or_freq: u64,
    sample_type: u64,
    read_format: u64,
    flags: u64,
    wakeup_events_or_watermark: u32,
    bp_type: u32,
    config1: u64,
    config2: u64,
    branch_sample_type: u64,
    sample_regs_user: u64,
    sample_stack_user: u32,
    clockid: i32,
    sample_regs_intr: u64,
    aux_watermark: u32,
    sample_max_stack: u16,
    reserved_2: u16,
    aux_sample_size: u32,
    reserved_3: u32,
    sig_data: u64,
    config3: u64,
}

const PERF_TYPE_HARDWARE: u32 = 0;
const PERF_COUNT_HW_INSTRUCTIONS: u64 = 1;
const PERF_FLAG_DISABLED: u64 = 1 << 0;
const PERF_FLAG_EXCLUDE_KERNEL: u64 = 1 << 5;
const PERF_FLAG_EXCLUDE_HV: u64 = 1 << 6;
const PERF_EVENT_IOC_ENABLE: libc::c_ulong = 0x2400;
const PERF_EVENT_IOC_DISABLE: libc::c_ulong = 0x2401;
const PERF_EVENT_IOC_RESET: libc::c_ulong = 0x2403;

pub struct PmuCounter {
    fd: libc::c_int,
}

impl PmuCounter {
    pub fn new() -> Self {
        let mut pe: PerfEventAttr = unsafe { std::mem::zeroed() };
        pe.type_ = PERF_TYPE_HARDWARE;
        pe.size = std::mem::size_of::<PerfEventAttr>() as u32;
        pe.config = PERF_COUNT_HW_INSTRUCTIONS;
        pe.flags = PERF_FLAG_DISABLED | PERF_FLAG_EXCLUDE_KERNEL | PERF_FLAG_EXCLUDE_HV;
        let fd = unsafe {
            libc::syscall(
                libc::SYS_perf_event_open,
                &pe as *const PerfEventAttr,
                0 as libc::pid_t,
                -1 as libc::c_int,
                -1 as libc::c_int,
                0 as libc::c_ulong,
            ) as libc::c_int
        };
        let req = env::var("ZED_BENCH_REQUIRE_PMU").unwrap_or_default();
        if fd < 0 && req == "1" {
            eprintln!("FATAL: perf_event_open failed with ZED_BENCH_REQUIRE_PMU=1");
            process::exit(2);
        }
        Self { fd }
    }

    pub fn start(&self) {
        if self.fd >= 0 {
            unsafe {
                libc::ioctl(self.fd, PERF_EVENT_IOC_RESET, 0);
                libc::ioctl(self.fd, PERF_EVENT_IOC_ENABLE, 0);
            }
        }
    }

    pub fn stop(&self) -> u64 {
        let mut count: u64 = 0;
        if self.fd >= 0 {
            unsafe {
                libc::ioctl(self.fd, PERF_EVENT_IOC_DISABLE, 0);
                let n = libc::read(
                    self.fd,
                    &mut count as *mut u64 as *mut libc::c_void,
                    std::mem::size_of::<u64>(),
                );
                if n != std::mem::size_of::<u64>() as isize {
                    count = 0;
                }
            }
        }
        count
    }
}

impl Drop for PmuCounter {
    fn drop(&mut self) {
        if self.fd >= 0 {
            unsafe {
                libc::close(self.fd);
            }
        }
    }
}

// ---- Shared 31-bit Mersenne prime checksums ----

pub const CHK_MOD: i64 = 2_147_483_647;
const CHK_MUL: i64 = 16_777_619;

#[inline]
pub fn chk_mix(acc: i64, val: i64) -> i64 {
    let mut v = val % CHK_MOD;
    if v < 0 {
        v += CHK_MOD;
    }
    (acc * CHK_MUL + v + 31) % CHK_MOD
}

#[inline]
pub fn chk_mix_u64(acc: i64, val: u64) -> i64 {
    let lo = (val & 0xFFFF_FFFF) as i64;
    let hi = ((val >> 32) & 0xFFFF_FFFF) as i64;
    chk_mix(chk_mix(acc, lo), hi)
}

#[inline]
pub fn chk_mix_double(acc: i64, val: f64) -> i64 {
    chk_mix_u64(acc, val.to_bits())
}

#[inline]
pub fn chk_hash_bytes(data: &[u8]) -> i64 {
    let mut h: i64 = 2_166_136_261 % CHK_MOD;
    for &b in data {
        h = (h * CHK_MUL + (b as i64) + 1) % CHK_MOD;
    }
    h
}

pub fn make_blob(n: usize, mul: u32, add: u32) -> Vec<u8> {
    (0..n)
        .map(|i| (((i as u32).wrapping_mul(mul).wrapping_add(add)) & 0xFF) as u8)
        .collect()
}

pub fn map_key(i: usize) -> String {
    format!("k{i:02}")
}

// ---- Row formatting, benchmarking, and wire dump/verify ----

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

    // 1. buffa_owned serialize (fresh M -> encode)
    {
        let mut sink: u64 = 0;
        for _ in 0..64 {
            out_buf.clear();
            let msg = build_owned();
            msg.encode(&mut out_buf);
            sink = sink.wrapping_add(out_buf[0] as u64);
        }
        alloc_reset_and_start();
        pmu.start();
        let t0 = Instant::now();
        for _ in 0..iters {
            out_buf.clear();
            let msg = build_owned();
            black_box(&msg).encode(&mut out_buf);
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

    // 2. buffa_owned deserialize (decode_from_slice + checksum)
    {
        let mut last_chk = 0;
        for _ in 0..64 {
            let msg = M::decode_from_slice(black_box(wire_slice)).expect("owned decode");
            last_chk = chk_owned(&msg);
        }
        assert_eq!(last_chk, expected_chk, "buffa_owned mismatch on {name}");
        alloc_reset_and_start();
        pmu.start();
        let t0 = Instant::now();
        for _ in 0..iters {
            let msg = M::decode_from_slice(black_box(wire_slice)).expect("owned decode");
            last_chk = black_box(chk_owned(&msg));
        }
        let elapsed_ns = t0.elapsed().as_nanos() as f64;
        let insns = pmu.stop();
        let (allocs, bytes) = alloc_stop();
        print_row(
            "buffa_owned",
            name,
            "deserialize",
            wlen,
            last_chk,
            elapsed_ns / iters as f64,
            insns as f64 / iters as f64,
            allocs as f64 / iters as f64,
            bytes as f64 / iters as f64,
        );
    }

    // 3. buffa_view serialize (borrowed view from StaticData -> encode_with_cache)
    {
        let view = build_view(sd);
        assert_eq!(chk_view(&view), expected_chk, "buffa_view mismatch on {name}");
        let mut cache = SizeCache::new();
        let mut sink: u64 = 0;
        for _ in 0..64 {
            out_buf.clear();
            view.encode_with_cache(&mut cache, &mut out_buf);
            sink = sink.wrapping_add(out_buf[0] as u64);
        }
        alloc_reset_and_start();
        pmu.start();
        let t0 = Instant::now();
        for _ in 0..iters {
            out_buf.clear();
            black_box(&view).encode_with_cache(&mut cache, &mut out_buf);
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

    // 4. buffa_view deserialize (decode_view + checksum)
    {
        let mut last_chk = 0;
        for _ in 0..64 {
            let v = V::decode_view(black_box(wire_slice)).expect("view decode");
            last_chk = chk_view(&v);
        }
        assert_eq!(last_chk, expected_chk, "buffa_view dec mismatch on {name}");
        alloc_reset_and_start();
        pmu.start();
        let t0 = Instant::now();
        for _ in 0..iters {
            let v = V::decode_view(black_box(wire_slice)).expect("view decode");
            last_chk = black_box(chk_view(&v));
        }
        let elapsed_ns = t0.elapsed().as_nanos() as f64;
        let insns = pmu.stop();
        let (allocs, bytes) = alloc_stop();
        print_row(
            "buffa_view",
            name,
            "deserialize",
            wlen,
            last_chk,
            elapsed_ns / iters as f64,
            insns as f64 / iters as f64,
            allocs as f64 / iters as f64,
            bytes as f64 / iters as f64,
        );
    }

    // 5. buffa_lazy deserialize (decode_lazy + lazy traversal checksum)
    {
        let mut last_chk = 0;
        for _ in 0..64 {
            let lv = L::decode_lazy(black_box(wire_slice)).expect("lazy decode");
            last_chk = chk_lazy(&lv);
        }
        assert_eq!(last_chk, expected_chk, "buffa_lazy dec mismatch on {name}");
        alloc_reset_and_start();
        pmu.start();
        let t0 = Instant::now();
        for _ in 0..iters {
            let lv = L::decode_lazy(black_box(wire_slice)).expect("lazy decode");
            last_chk = black_box(chk_lazy(&lv));
        }
        let elapsed_ns = t0.elapsed().as_nanos() as f64;
        let insns = pmu.stop();
        let (allocs, bytes) = alloc_stop();
        print_row(
            "buffa_lazy",
            name,
            "deserialize",
            wlen,
            last_chk,
            elapsed_ns / iters as f64,
            insns as f64 / iters as f64,
            allocs as f64 / iters as f64,
            bytes as f64 / iters as f64,
        );
    }
}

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
    let got_owned = match M::decode_from_slice(raw) {
        Ok(m) => chk_owned(&m),
        Err(e) => {
            eprintln!("ERROR: buffa owned decode failed for {name}: {e}");
            return false;
        }
    };
    let got_view = match V::decode_view(raw) {
        Ok(v) => chk_view(&v),
        Err(e) => {
            eprintln!("ERROR: buffa view decode failed for {name}: {e}");
            return false;
        }
    };
    let got_lazy = match L::decode_lazy(raw) {
        Ok(lv) => chk_lazy(&lv),
        Err(e) => {
            eprintln!("ERROR: buffa lazy decode failed for {name}: {e}");
            return false;
        }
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
