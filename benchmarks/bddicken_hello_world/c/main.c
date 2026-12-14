/*
 * bddicken_hello_world - Exact C reference matching https://github.com/bddicken/languages/tree/main/hello-world
 *
 * Prints "Hello, World!\n" and exits 0. Benchmarked by cold process startup + stdout + exit latency.
 */
#include <stdio.h>

int main(void) {
    printf("Hello, World!\n");
    return 0;
}
