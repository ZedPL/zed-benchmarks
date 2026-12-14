//! bddicken_fibonacci - Exact Rust reference matching
//! https://github.com/bddicken/languages/tree/main/fibonacci
//!
//! Naive recursive fibonacci(n) with early return for n < 2 and two recursive calls.
//! Usage: bddicken_fibonacci [N] (default N = 37 -> 24157817)

#![forbid(unsafe_code)]

#[inline(never)]
fn fibonacci(n: i32) -> i32 {
    if n < 2 {
        n
    } else {
        fibonacci(n - 1) + fibonacci(n - 2)
    }
}

fn main() {
    let n: i32 = std::env::args()
        .nth(1)
        .and_then(|s| s.parse().ok())
        .unwrap_or(37)
        .clamp(0, 47);
    println!("{}", fibonacci(n));
}
