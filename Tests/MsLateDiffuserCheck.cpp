#include "ScatterSmear.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

namespace {
bool trackAllocations = false;
size_t allocationCount = 0;
size_t deallocationCount = 0;
constexpr double pi = 3.14159265358979323846;
constexpr double expectedEnergy = 0.4*0.4 + 0.6*0.6 - 2*0.4*0.6*0.48*0.58*0.68;
const double expectedGain = std::sqrt (expectedEnergy);
}

void* operator new (size_t n)
{
    if (trackAllocations) ++allocationCount;
    if (void* p = std::malloc (n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (size_t n) { return ::operator new (n); }
void operator delete (void* p) noexcept
{
    if (trackAllocations && p) ++deallocationCount;
    std::free (p);
}
void operator delete[] (void* p) noexcept { ::operator delete (p); }
void operator delete (void* p, size_t) noexcept { ::operator delete (p); }
void operator delete[] (void* p, size_t) noexcept { ::operator delete (p); }

// Freeze the selected timing contract independently of production float arithmetic.
// Side delays are 43.5/56.2 of the prior 9.4/17.8/29 ms bank; Mid is unchanged.
// Pin rounded samples at the supported regression rates so reverting the timing
// or accidentally scaling Mid cannot pass by sharing production calculations.
static std::array<int, 3> expectedDelays (int fs, bool side)
{
    if (fs == 44100) return side ? std::array<int, 3> {321, 608, 990}
                                 : std::array<int, 3> {313, 591, 1014};
    if (fs == 48000) return side ? std::array<int, 3> {349, 661, 1077}
                                 : std::array<int, 3> {341, 643, 1104};
    return side ? std::array<int, 3> {698, 1323, 2155}
                : std::array<int, 3> {682, 1286, 2208};
}

// An independently indexed delay reference, with one buffer per actual delay.
// Production uses a larger circular buffer, so shared indexing mistakes do not
// make the reference silently agree. The same scalar applies to both channels.
static std::vector<float> reference (const std::vector<float>& input, int fs, bool side)
{
    const auto delays = expectedDelays (fs, side);
    constexpr float gains[3] {0.48f, 0.58f, 0.68f};
    std::array<std::vector<float>, 3> buffers;
    std::array<size_t, 3> write {};
    for (int s = 0; s < 3; ++s)
        buffers[s].resize (size_t (delays[s]));
    auto result = input;
    for (auto& x : result)
    {
        for (int s = 0; s < 3; ++s)
        {
            const float y = -gains[s]*x + buffers[s][write[s]];
            buffers[s][write[s]] = x + gains[s]*y;
            write[s] = (write[s]+1) % buffers[s].size();
            x = y;
        }
        x *= float (expectedGain);
    }
    return result;
}

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const auto step = std::polar (1.0, -2*pi/double (len));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1, 0);
            for (size_t j = 0; j < len/2; ++j)
            {
                const auto u = a[i+j], v = a[i+j+len/2]*w;
                a[i+j] = u+v; a[i+j+len/2] = u-v; w *= step;
            }
        }
    }
}

int main()
{
    int failures=0;
    auto check=[&](bool ok,const char* name){if(!ok){std::printf("FAIL %s\n",name);++failures;}};
    std::printf("Expected fixed gain %.12f energy %.12f\n",expectedGain,expectedEnergy);
    for(int fs:{44100,48000,96000})
    {
        size_t n=1;while(n<size_t(fs*3))n<<=1;
        std::vector<float> impulse(n);impulse[0]=1;
        std::array<double, 2> centroidSamples {};
        for(int mode=0;mode<2;++mode)
        {
            auto l=impulse,r=impulse;if(mode)r[0]=-1;
            fr::LateChannelDiffuser stage;stage.prepare(fs);
            trackAllocations=true;stage.process(l.data(),r.data(),int(n));trackAllocations=false;
            const auto wholeL=l,wholeR=r;
            auto expected=reference(impulse,fs,mode==1);
            double e=0,weightedEnergy=0,wrong=0,err=0;std::vector<std::complex<double>> spectrum(n);
            for(size_t i=0;i<n;++i){double m=.5*(l[i]+r[i]),s=.5*(l[i]-r[i]),v=mode?s:m;wrong=std::max(wrong,std::abs(mode?m:s));e+=v*v;weightedEnergy+=double(i)*v*v;err=std::max(err,std::abs(v-expected[i]));spectrum[i]=v;}
            fft(spectrum);double lo=1000,hi=-1000;
            for(size_t k=0;k<=n/2;++k){double d=20*std::log10(std::max(std::abs(spectrum[k]),1e-30));lo=std::min(lo,d);hi=std::max(hi,d);}
            std::printf("fs=%d basis=%s energy=%.10f crossPeak=%.9g refMaxError=%.9g magnitudeDb=[%.8f,%.8f]\n",fs,mode?"Side":"Mid",e,wrong,err,lo,hi);
            // For a cascade of causal unity-magnitude allpasses, the normalized
            // impulse-energy centroid equals the sum of integer delay lengths.
            // A delay regression must inspect time as well as spectral magnitude.
            const auto delays = expectedDelays (fs, mode == 1);
            const int expectedCentroid = delays[0] + delays[1] + delays[2];
            centroidSamples[mode] = weightedEnergy / e;
            std::printf ("fs=%d basis=%s delays=[%d,%d,%d] centroidSamples=%.9f expected=%d centroidMs=%.9f\n",
                         fs, mode ? "Side" : "Mid", delays[0], delays[1], delays[2],
                         centroidSamples[mode], expectedCentroid, 1000*centroidSamples[mode]/fs);
            check(std::abs(centroidSamples[mode]-expectedCentroid)<0.002,
                  "impulse energy centroid matches selected rounded delay sum");
            check(wrong==0,"pure Mid/Side input cannot become opposite basis");
            check(std::abs(e-expectedEnergy)<2e-6,"fixed analytic branch energy");
            check(err<2e-6,"independent per-delay allpass reference");
            check(hi-lo<.005,"branch full-band allpass magnitude");
            stage.reset();l=impulse;r=impulse;if(mode)r[0]=-1;
            trackAllocations=true;
            for(size_t i=0,b=0;i<n;++b){constexpr size_t sizes[]={1,7,64,137,511,1024};auto c=std::min(sizes[b%6],n-i);stage.process(l.data()+i,r.data()+i,int(c));i+=c;}
            trackAllocations=false;
            check(l==wholeL&&r==wholeR,"reset and varied block partition are bit exact");
            l.assign(n,0);r.assign(n,0);trackAllocations=true;stage.reset();stage.process(l.data(),r.data(),int(n));stage.process(nullptr,r.data(),100);stage.process(l.data(),nullptr,100);stage.process(l.data(),r.data(),0);trackAllocations=false;
            check(std::all_of(l.begin(),l.end(),[](float x){return x==0;})&&std::all_of(r.begin(),r.end(),[](float x){return x==0;}),"reset clears all tail and invalid blocks do not corrupt state");
        }
        check(std::abs(centroidSamples[1]-centroidSamples[0])<1.002,
              "Mid/Side bank mean delays agree within one rounding sample");
        std::vector<float> mid(n),side(n);unsigned rng=0x9437u;
        for(size_t i=0;i<n;++i){rng=rng*1664525u+1013904223u;mid[i]=(float(rng>>8)/8388608.f-1)*8;rng=rng*1664525u+1013904223u;side[i]=(float(rng>>8)/8388608.f-1)*8;}
        auto refMid=reference(mid,fs,false),refSide=reference(side,fs,true);
        for(float width:{.5f,1.f,1.6f})
        {
            std::vector<float> l(n),r(n);double inE=0;
            for(size_t i=0;i<n;++i){l[i]=mid[i]+width*side[i];r[i]=mid[i]-width*side[i];inE+=double(l[i])*l[i]+double(r[i])*r[i];}
            fr::LateChannelDiffuser stage;stage.prepare(fs);trackAllocations=true;stage.process(l.data(),r.data(),int(n));trackAllocations=false;
            double mErr=0,sErr=0,outE=0,peak=0;bool finite=true;
            for(size_t i=0;i<n;++i){mErr=std::max(mErr,std::abs(.5*(l[i]+r[i])-refMid[i]));sErr=std::max(sErr,std::abs(.5*(l[i]-r[i])-width*refSide[i]));finite=finite&&std::isfinite(l[i])&&std::isfinite(r[i]);outE+=double(l[i])*l[i]+double(r[i])*r[i];peak=std::max(peak,std::max(std::abs(double(l[i])),std::abs(double(r[i]))));}
            std::printf("fs=%d width=%.1f midMaxError=%.9g scaledSideMaxError=%.9g energyRatio=%.9f peak=%.9f\n",fs,width,mErr,sErr,outE/inE,peak);
            check(mErr<3e-5&&sErr<3e-5,"M/S diffusion preserves Mid and commutes with Side width");
            check(finite&&outE<=expectedEnergy*inE*1.00001,"large finite stereo input stays finite and energy-bounded");
        }
    }
    std::printf("process/reset allocations=%zu deallocations=%zu\n",allocationCount,deallocationCount);
    check(allocationCount==0&&deallocationCount==0,"no process/reset C++ heap allocations or frees");
    std::printf("MsLateDiffuserCheck failures=%d\n",failures);return failures?1:0;
}
