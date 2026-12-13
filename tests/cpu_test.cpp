#include "../src/patterns.h"
#include <cassert>
#include <iostream>
extern "C" void cpu_avx(uint32_t,uint32_t,unsigned,uint32_t*);
extern "C" void cpu_fma(unsigned,float*);
int main(){for(uint32_t k=0;k<16;k++){uint32_t out[8];cpu_avx(8*k,0x12345678u+k,4096,out);for(uint32_t j=0;j<8;j++)assert(out[j]==compute_ref(8*k+j,0x12345678u+k,4096));}float out[8];cpu_fma(4096,out);for(unsigned j=0;j<8;j++)assert(out[j]==j+1+4096*0.125f);std::cout<<"OK: AVX2 and FMA results match scalar references\n";}
