/*
 * tiny_static_hello - Compile-time constant-foldable static banner + FNV-1a checksum (C11 baseline).
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

static const char BANNER[] =
    "Zed Tiny Static Benchmark\n"
    "Profile: S0-PE Tier-0 Static Syscall ELF64\n"
    "Zero dynamic loader, zero libc startup.\n";

static const unsigned char SIG_BYTES[8] = { 'Z', 'E', 'D', '-', 'T', '0', '!', '\n' };

static uint32_t sig_checksum(void) {
    uint32_t h = FNV1A_OFFSET_32;
    for (size_t i = 0; i < sizeof(SIG_BYTES); ++i) {
        h = (h ^ (uint32_t)SIG_BYTES[i]) * FNV1A_PRIME_32;
    }
    return h;
}

int main(void) {
    uint32_t chk = sig_checksum();
    printf("%schk=%" PRIu32 "\n", BANNER, chk);
    return 0;
}
