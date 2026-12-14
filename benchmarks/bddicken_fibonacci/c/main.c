/*
 * bddicken_fibonacci - Exact C reference matching https://github.com/bddicken/languages/tree/main/fibonacci
 *
 * Naive recursive fibonacci(n) with early return for n < 2 and two recursive calls,
 * with no memoization/tail-recursion hints (matches bddicken/languages/fibonacci/c/fibonacci.c).
 *
 * Usage: bddicken_fibonacci [N] (default N = 37 -> 24157817)
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static int32_t fibonacci(int32_t n) {
    if (n < 2) {
        return n;
    }
    return fibonacci(n - 1) + fibonacci(n - 2);
}

int main(int argc, char **argv) {
    int32_t n = (argc > 1) ? atoi(argv[1]) : 37;
    if (n < 0) {
        n = 0;
    }
    if (n > 47) {
        n = 47;
    }
    printf("%d\n", fibonacci(n));
    return 0;
}
