RWStructuredBuffer<uint> result : register(u0);
cbuffer Params : register(b0) { uint seed; uint rounds; uint count; uint pad; };
[numthreads(256,1,1)]
void main(uint3 id: SV_DispatchThreadID) {
    if(id.x>=count) return;
    uint x=id.x ^ seed;
    [loop] for(uint i=0;i<rounds;i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        x=x*1664525u+1013904223u;
    }
    result[id.x]=x;
}
