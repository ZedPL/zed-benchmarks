//! bddicken_loops - Exact Rust reference matching
//! https://github.com/bddicken/languages/tree/main/loops
//!
//! 10,000 x 10,000 nested loop (a[i] += j % u; a[i] += r; return a[r]), default u = 40 -> 201027.

#![forbid(unsafe_code)]

#[inline(never)]
fn loops(u: i32) -> i32 {
    let r = (((42_i64 * 1_103_515_245 + 12_345) & 0x7FFF_FFFF) % 10_000) as usize;
    let mut a = [0_i32; 10_000];
    for elem in &mut a {
        for j in 0..10_000_i32 {
            *elem += j % u;
        }
        *elem += r as i32;
    }
    a[r]
}

fn main() {
    let u: i32 = std::env::args()
        .nth(1)
        .and_then(|s| s.parse().ok())
        .unwrap_or(40)
        .clamp(1, 10_000);
    println!("{}", loops(u));
}
