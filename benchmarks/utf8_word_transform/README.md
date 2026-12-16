# `utf8_word_transform`

Deterministic multi-stage UTF-8 corpus scanner, word tokenizer, Unicode/ASCII case-folder, and canonical 32-bit FNV-1a digest comparing idiomatic pure Zed (`utf8_word_transform.zed`) against a clean modular C baseline (`utf8_word_transform.c`).

## Workload
1. **Corpus synthesis (`N` bytes):** Deterministically generates an exact `N`-byte valid UTF-8 byte stream (`seed = 246813579`) mixing ASCII uppercase/lowercase letters, decimal digits, punctuation delimiters, 2-byte UTF-8 Latin-1 Supplement characters (`0xC3 0x80..0xBF`), and 3-byte UTF-8 em-dash punctuation (`0xE2 0x80 0x94`).
2. **Stage 1 — UTF-8 codepoint scan:** Walks the `N`-byte stream, classifying 1-, 2-, and 3-byte UTF-8 sequences and counting total `codepoints` and multi-byte sequences (`utf8_multi`).
3. **Stage 2 — Word tokenization & case-folding:** Splits words across ASCII/UTF-8 delimiters and folds ASCII uppercase (`A..=Z` -> `a..=z`) and UTF-8 Latin-1 uppercase (`U+00C0..U+00DE` excluding `U+00D7` `×`) into a transformed output buffer while counting `words` and `folded` letters.
4. **Stage 3 — FNV-1a digest:** Computes the canonical 32-bit FNV-1a hash (`offset = 0x811C9DC5`, `prime = 0x01000193`) over the transformed `N`-byte output.

## Build & Run
```bash
# C baseline
gcc -O3 -march=native -flto -Wall -Wextra -Werror utf8_word_transform.c -o utf8_word_transform_c
strip --strip-all utf8_word_transform_c
./utf8_word_transform_c 4096

# Pure Zed (AOT ELF)
zedc fmt --check utf8_word_transform.zed
zedc check --deny-warnings --dot-assign utf8_word_transform.zed
zedc build --strip --opt release --dot-assign utf8_word_transform.zed -o utf8_word_transform_zed
zedc check-exe --dot-assign utf8_word_transform_zed utf8_word_transform.zed
./utf8_word_transform_zed 4096

# Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 512 --runs 5 utf8_word_transform.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 64`: `bytes=64 codepoints=51 words=8 folded=13 utf8_multi=11 fnv32=27723f7f`
- `N = 512`: `bytes=512 codepoints=392 words=81 folded=116 utf8_multi=89 fnv32=314a36ec`
- `N = 4096`: `bytes=4096 codepoints=3068 words=596 folded=923 utf8_multi=762 fnv32=4b481410`
- `N = 65536`: `bytes=65536 codepoints=49704 words=9756 folded=15377 utf8_multi=11873 fnv32=5fd1fc9a`
- `N = 524288`: `bytes=524288 codepoints=397220 words=78134 folded=122940 utf8_multi=95224 fnv32=6b203de7`
