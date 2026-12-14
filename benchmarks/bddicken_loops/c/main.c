/*
 * bddicken_loops - Exact C reference matching https://github.com/bddicken/languages/tree/main/loops
 *
 * Workload (parameter u = argv[1], default 40, clamped to 1..=10000):
 *   r = ((42 * 1103515245 + 12345) & 0x7FFFFFFF) % 10000   (deterministic seed matching range 0..9999)
 *   int32_t a[10000] = {0};
 *   for (int i = 0; i < 10000; i++) {
 *     for (int j = 0; j < 10000; j++) {
 *       a[i] = a[i] + j % u;
 *     }
 *     a[i] += r;
 *   }
 *   return a[r];
 *
 * Output for u=40, r=6027: 201027 (within bddicken/languages/loops expected [195000..=204999]).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static int32_t loops(int32_t u) {
    int32_t r = (int32_t)(((INT64_C(42) * INT64_C(1103515245) + INT64_C(12345)) & INT64_C(0x7FFFFFFF)) % 10000);
    int32_t a[10000] = {0};
    for (int32_t i = 0; i < 10000; i++) {
        for (int32_t j = 0; j < 10000; j++) {
            a[i] = a[i] + j % u;
        }
        a[i] += r;
    }
    return a[r];
}

int main(int argc, char **argv) {
    int32_t u = (argc > 1) ? atoi(argv[1]) : 40;
    if (u < 1) {
        u = 1;
    }
    if (u > 10000) {
        u = 10000;
    }
    printf("%d\n", loops(u));
    return 0;
}
