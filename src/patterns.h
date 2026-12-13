#pragma once
#include <cstdint>
#include <cstddef>
// Unsigned arithmetic: same wraparound semantics in C++, AVX2 and HLSL.
inline uint32_t mix32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15;
    x *= 0x846ca68bu; return x ^ (x >> 16);
}
inline uint32_t step32(uint32_t x) {
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return x * 1664525u + 1013904223u;
}
inline uint32_t compute_ref(uint32_t index, uint32_t seed, unsigned rounds) {
    uint32_t x = index ^ seed;
    for (unsigned i=0; i<rounds; ++i) x=step32(x);
    return x;
}
inline uint32_t data_word(uint64_t word, uint32_t seed) {
    return mix32(uint32_t(word) ^ mix32(uint32_t(word >> 32) ^ seed));
}
inline void fill_words(uint32_t* dst, size_t words, uint64_t offset, uint32_t seed) {
    for(size_t i=0;i<words;++i) dst[i]=data_word(offset+i,seed);
}
inline size_t first_mismatch(const uint32_t* a,const uint32_t* b,size_t n) {
    for(size_t i=0;i<n;++i) if(a[i]!=b[i]) return i;
    return n;
}
