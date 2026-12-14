"""bddicken_fibonacci - Exact Python reference matching
https://github.com/bddicken/languages/tree/main/fibonacci

Naive recursive fibonacci(n) with early return for n < 2 and two recursive calls.
Usage: python3 main.py [N] (default N = 37 -> 24157817)
"""
import sys


def fibonacci(n: int) -> int:
    if n < 2:
        return n
    return fibonacci(n - 1) + fibonacci(n - 2)


def main() -> None:
    try:
        raw = int(sys.argv[1]) if len(sys.argv) > 1 else 37
    except ValueError:
        raw = 37
    n = max(0, min(47, raw))
    print(fibonacci(n))


if __name__ == "__main__":
    main()
