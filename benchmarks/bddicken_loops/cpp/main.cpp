// bddicken_loops - Exact C++ reference matching https://github.com/bddicken/languages/tree/main/loops
//
// 10,000 x 10,000 nested loop (a[i] += j % u; a[i] += r; return a[r]), default u = 40 -> 201027.
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static std::int32_t loops(std::int32_t u) {
    std::int32_t r = static_cast<std::int32_t>(
        ((INT64_C(42) * INT64_C(1103515245) + INT64_C(12345)) & INT64_C(0x7FFFFFFF)) % 10000
    );
    std::int32_t a[10000] = {0};
    for (std::int32_t i = 0; i < 10000; i++) {
        for (std::int32_t j = 0; j < 10000; j++) {
            a[i] = a[i] + j % u;
        }
        a[i] += r;
    }
    return a[r];
}

int main(int argc, char **argv) {
    std::int32_t u = (argc > 1) ? std::atoi(argv[1]) : 40;
    if (u < 1) {
        u = 1;
    }
    if (u > 10000) {
        u = 10000;
    }
    std::printf("%d\n", loops(u));
    return 0;
}
