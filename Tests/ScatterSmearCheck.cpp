#include "ScatterSmear.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

// Independent allpass reference: each channel advances each stage once/sample.
static std::vector<float> reference(const std::vector<float>& in, int fs)
{
    std::array<std::vector<float>,4> delay;
    std::array<int,4> w{};
    constexpr float ms[]{.40f,.71f,1.15f,1.85f};
    for(int k=0;k<4;++k) delay[k].resize(std::clamp(int(std::lround(ms[k]*.001f*fs)),3,254));
    auto out=in;
    for(auto& x:out) for(int k=0;k<4;++k) {
        const float g=.52f+.06f*k;
        const float y=-g*x+delay[k][w[k]];
        delay[k][w[k]]=x+g*y;
        w[k]=(w[k]+1)%int(delay[k].size()); x=y;
    }
    return out;
}
int main()
{
    int failures=0;
    auto check=[&](bool ok,const char* label){if(!ok){std::printf("FAIL %s\n",label);++failures;}};
    for(int fs:{44100,48000,96000}) {
        std::vector<float> impulse(fs),left,right;impulse[0]=1;left=right=impulse;
        fr::ScatterSmear smear;smear.prepare(fs);smear.snapWet(1);smear.process(left.data(),right.data(),fs);
        auto expected=reference(impulse,fs);double energy=0,err=0;
        for(int i=0;i<fs;++i){energy+=double(left[i])*left[i];err=std::max(err,double(std::abs(left[i]-expected[i])));}
        std::printf("fs %d energy %.9f referenceMaxError %.9g\n",fs,energy,err);
        check(std::abs(energy-1)<2e-5,"unit allpass impulse energy");
        check(err<1e-6,"correct allpass delay and recurrence");
        check(left==right,"identical channels remain identical");
        smear.reset();smear.snapWet(1);left=impulse;right.assign(fs,0);
        for(int i=0;i<fs;i+=137)smear.process(left.data()+i,right.data()+i,std::min(137,fs-i));
        check(left==expected,"reset and block partition invariance");
        check(std::all_of(right.begin(),right.end(),[](float x){return x==0;}),"no channel crosstalk");
        smear.reset();smear.snapWet(1);left=impulse;smear.process(left.data(),nullptr,fs);
        check(left==expected,"mono null-right uses correct clock");
        smear.reset();left.assign(fs,0);right.assign(fs,0);smear.process(left.data(),right.data(),fs);
        check(std::all_of(left.begin(),left.end(),[](float x){return x==0;}),"reset clears tail");
    }
    std::printf("ScatterSmearCheck failures=%d\n",failures);return failures?1:0;
}
