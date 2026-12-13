"""levenshtein_dp - Deterministic large-scale Levenshtein edit-distance wavefront
dynamic programming over two pseudo-random 4-letter (ACGT-like) sequences (Python).

Classic O(min(m, n)) single-row recurrence with a carried diagonal.
Usage: python3 main.py [N] (default N = 1000)
"""
import sys

MASK56 = 0x00FFFFFFFFFFFFFF
MAX_N = 100000


def main():
    try:
        raw = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    except ValueError:
        raw = 0
    m = max(4, min(MAX_N, raw))
    n = m - m // 4

    rng = 42
    a = []
    for _ in range(m):
        rng = (rng * 1103515245 + 12345) & 0x7FFFFFFF
        a.append((rng >> 16) & 3)
    b = []
    for _ in range(n):
        rng = (rng * 1103515245 + 12345) & 0x7FFFFFFF
        b.append((rng >> 16) & 3)

    prev = list(range(n + 1))
    col_chk = n & MASK56
    mask56 = MASK56
    for i in range(1, m + 1):
        ai = a[i - 1]
        left = i
        cur = [i]
        append = cur.append
        # zip(prev, prev[1:], b) yields (D[i-1][j-1], D[i-1][j], b[j-1]) for j = 1..=n.
        for diag, up, bj in zip(prev, prev[1:], b):
            v = diag if ai == bj else diag + 1
            if up < left:
                if up + 1 < v:
                    v = up + 1
            elif left + 1 < v:
                v = left + 1
            append(v)
            left = v
        prev = cur
        col_chk = (col_chk * 31 + left) & mask56

    row_chk = 0
    for v in prev:
        row_chk = (row_chk * 31 + v) & mask56

    print(f"m={m} n={n} dist={prev[n]} row_chk={row_chk:014x} col_chk={col_chk:014x}")


if __name__ == "__main__":
    main()
