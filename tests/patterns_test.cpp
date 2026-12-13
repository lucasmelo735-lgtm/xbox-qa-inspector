#include "../src/patterns.h"
#include <array>
#include <cassert>
#include <iostream>
int main(){
    assert(mix32(0)==0);
    assert(step32(0)==1013904223u);
    assert(compute_ref(1,1,0)==0);
    assert(compute_ref(1,1,1)==1013904223u);
    assert(compute_ref(3,0x12345678u,256)==0x19e9f6adu);
    std::array<uint32_t,1024> a,b;
    fill_words(a.data(),a.size(),0,12345);
    fill_words(b.data(),b.size(),0,12345);
    assert(first_mismatch(a.data(),b.data(),a.size())==a.size());
    b[743]^=1;
    assert(first_mismatch(a.data(),b.data(),a.size())==743);
    fill_words(b.data(),b.size(),1024,12345);
    assert(first_mismatch(a.data(),b.data(),a.size())<a.size());
    fill_words(b.data(),b.size(),0,12346);
    assert(first_mismatch(a.data(),b.data(),a.size())<a.size());
    std::cout << "OK: deterministic patterns, offset distinction, seed distinction and injected mismatch\n";
}
