"""bddicken_loops - Exact Python reference matching
https://github.com/bddicken/languages/tree/main/loops

10,000 x 10,000 nested loop (a[i] += j % u; a[i] += r; return a[r]), default u = 40 -> 201027.
"""
import sys


def loops(u: int) -> int:
    r = ((42 * 1103515245 + 12345) & 0x7FFFFFFF) % 10000
    a = [0] * 10000
    for i in range(10000):
        for j in range(10000):
            a[i] = a[i] + j % u
        a[i] += r
    return a[r]


def main() -> None:
    try:
        raw = int(sys.argv[1]) if len(sys.argv) > 1 else 40
    except ValueError:
        raw = 40
    u = max(1, min(10000, raw))
    print(loops(u))


if __name__ == "__main__":
    main()
