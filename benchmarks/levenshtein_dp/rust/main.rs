//! levenshtein_dp - Deterministic large-scale Levenshtein edit-distance wavefront
//! dynamic programming over two pseudo-random 4-letter (ACGT-like) sequences (Rust).
//!
//! Classic O(min(m, n)) single-row in-place recurrence with a carried diagonal.
//! Usage: levenshtein_dp [N] (default N = 1000)

#![forbid(unsafe_code)]

const MASK56: u64 = 0x00FF_FFFF_FFFF_FFFF;
const MAX_N: i64 = 100_000;

fn next_rng(state: &mut i64) -> i64 {
    *state = (*state * 1_103_515_245 + 12_345) & 0x7FFF_FFFF;
    *state
}

fn main() {
    let raw: i64 = std::env::args()
        .nth(1)
        .and_then(|s| s.parse().ok())
        .unwrap_or(1000);
    let m = raw.clamp(4, MAX_N) as usize;
    let n = m - m / 4;

    let mut rng: i64 = 42;
    let a: Vec<u8> = (0..m).map(|_| ((next_rng(&mut rng) >> 16) & 3) as u8).collect();
    let b: Vec<u8> = (0..n).map(|_| ((next_rng(&mut rng) >> 16) & 3) as u8).collect();

    let mut row: Vec<u32> = (0..=n as u32).collect();
    let mut col_chk: u64 = (n as u64) & MASK56;

    for (i, &ai) in a.iter().enumerate() {
        let first = (i + 1) as u32;
        let mut diag = row[0];
        let mut left = first;
        row[0] = first;
        for (cell, &bj) in row[1..].iter_mut().zip(b.iter()) {
            let up = *cell;
            let sub = diag + u32::from(ai != bj);
            let ins_del = up.min(left) + 1;
            let v = sub.min(ins_del);
            *cell = v;
            diag = up;
            left = v;
        }
        col_chk = (col_chk * 31 + u64::from(row[n])) & MASK56;
    }

    let row_chk = row
        .iter()
        .fold(0u64, |chk, &v| (chk * 31 + u64::from(v)) & MASK56);

    println!(
        "m={m} n={n} dist={} row_chk={row_chk:014x} col_chk={col_chk:014x}",
        row[n]
    );
}
