#include "DspCommon.h"
#include <array>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
// Independent wide multiplication defines wraparound before the hash mixer.
static uint32_t reference(const std::array<int,6>& x, uint32_t seed) {
    constexpr uint32_t multipliers[] = {374761393u,668265263u,1274126177u,2246822519u,3266489917u,668265261u};
    uint32_t h=seed;
    for(int j=0;j<6;++j) {
        uint64_t product=uint64_t(uint32_t(x[j]))*uint64_t(multipliers[j]);
        uint32_t z=h^uint32_t(product);
        z ^= z>>16; z=uint32_t(uint64_t(z)*0x7feb352du);
        z ^= z>>15; z=uint32_t(uint64_t(z)*0x846ca68bu);
        z ^= z>>16; h=z;
    }
    return h;
}
int main() {
    constexpr int edges[]={INT_MIN,INT_MIN+1,-1000000,-16,-8,-4,-3,-2,-1,0,1,2,3,4,8,16,1000000,INT_MAX-1,INT_MAX};
    uint64_t count=0,digest=1469598103934665603ull;
    auto check=[&](std::array<int,6> x,uint32_t seed){
        auto actual=fr::hash6(x[0],x[1],x[2],x[3],x[4],x[5],seed);
        auto expected=reference(x,seed);
        if(actual!=expected){std::fprintf(stderr,"mismatch case %llu\n",(unsigned long long)count);std::exit(1);}
        digest^=actual;digest*=1099511628211ull;++count;
    };
    for(uint32_t seed:{0u,1u,0x12345678u,0xffffffffu}) {
        for(int edge:edges)for(int lane=0;lane<6;++lane){std::array<int,6> x{};x[lane]=edge;check(x,seed);}
        for(int a=-8;a<=8;++a)for(int b=-8;b<=8;++b)for(int c=-8;c<=8;++c)
          for(int d=0;d<2;++d)for(int e=0;e<2;++e)for(int f=0;f<2;++f)check({a,b,c,d,e,f},seed);
    }
    uint32_t rng=0x31415926u;
    for(int i=0;i<100000;++i){std::array<int,6>x{};for(auto&v:x){rng=rng*1664525u+1013904223u;v=int(int64_t(rng)+INT_MIN);}check(x,rng);}
    std::printf("cases=%llu digest=%016llx\n",(unsigned long long)count,(unsigned long long)digest);
}
