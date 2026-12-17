use std::alloc::{GlobalAlloc, Layout, System};
use std::env;
use std::process;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};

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

/// Resets and enables global heap-allocation counting.
pub fn alloc_reset_and_start() {
    ALLOC_COUNT.store(0, Ordering::Relaxed);
    ALLOC_BYTES.store(0, Ordering::Relaxed);
    TRACK_ALLOCS.store(true, Ordering::Release);
}

/// Disables global heap-allocation counting and returns `(allocs, bytes)`.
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

/// Linux `perf_event_open` handle counting user-space retired instructions.
pub struct PmuCounter {
    fd: libc::c_int,
}

impl Default for PmuCounter {
    fn default() -> Self {
        Self::new()
    }
}

impl PmuCounter {
    /// Opens a hardware retired-instruction counter; exits if `ZED_BENCH_REQUIRE_PMU=1` fails.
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

    /// Creates an inactive PMU handle (`fd = -1`) for fallback/unit testing.
    pub fn disabled() -> Self {
        Self { fd: -1 }
    }

    /// Returns `true` when the hardware PMU counter file descriptor is active.
    pub fn is_active(&self) -> bool {
        self.fd >= 0
    }

    /// Resets and enables the hardware retired-instruction counter.
    pub fn start(&self) {
        if self.fd >= 0 {
            unsafe {
                libc::ioctl(self.fd, PERF_EVENT_IOC_RESET, 0);
                libc::ioctl(self.fd, PERF_EVENT_IOC_ENABLE, 0);
            }
        }
    }

    /// Disables the counter and returns retired user-space instructions since [`Self::start`].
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
