#include <immintrin.h>
#include <cstdint>
// Separate translation unit, compiled with /arch:AVX2. Call only after CPUID + XGETBV.
extern "C" __declspec(noinline) void cpu_avx(uint32_t base,uint32_t seed,unsigned rounds,uint32_t* out) {
    __m256i x=_mm256_xor_si256(_mm256_setr_epi32(base,base+1,base+2,base+3,base+4,base+5,base+6,base+7),_mm256_set1_epi32(seed));
    for(unsigned r=0;r<rounds;++r){
        x=_mm256_xor_si256(x,_mm256_slli_epi32(x,13));
        x=_mm256_xor_si256(x,_mm256_srli_epi32(x,17));
        x=_mm256_xor_si256(x,_mm256_slli_epi32(x,5));
        x=_mm256_add_epi32(_mm256_mullo_epi32(x,_mm256_set1_epi32(1664525)),_mm256_set1_epi32(1013904223));
    }
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(out),x);
    _mm256_zeroupper();
}
// Exact binary fractions, arithmetic independently checked by scalar closed form.
extern "C" __declspec(noinline) void cpu_fma(unsigned iterations,float* out){
    __m256 x=_mm256_setr_ps(1,2,3,4,5,6,7,8);
    const __m256 a=_mm256_set1_ps(1.0f), b=_mm256_set1_ps(0.125f);
    for(unsigned i=0;i<iterations;++i) x=_mm256_fmadd_ps(x,a,b);
    _mm256_storeu_ps(out,x);
    _mm256_zeroupper();
}
