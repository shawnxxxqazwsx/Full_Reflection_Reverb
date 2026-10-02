#include "PluginProcessor.h"
#include "Parameters.h"
#include "Materials.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

namespace { thread_local bool countAudioAllocations = false; thread_local size_t audioAllocations = 0; }
void* operator new (std::size_t n) { if (countAudioAllocations) ++audioAllocations; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { return ::operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

namespace {
int failures = 0;
void expect (bool ok, const char* label) { std::printf ("%s %s\n", ok ? "PASS" : "FAIL", label); if (!ok) ++failures; }
void set (FullReflectionReverbProcessor& p, const char* id, float value) {
    auto* q = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id));
    if (q) q->setValueNotifyingHost (q->convertTo0to1 (value));
}
using Samples = std::vector<float>;
Samples render (FullReflectionReverbProcessor& p, int n, bool stimulus) {
    Samples out ((size_t)n * 2); juce::AudioBuffer<float> block (2, 256); juce::MidiBuffer midi;
    uint32_t seed = 0x1234abcdu;
    for (int done = 0; done < n;) {
        const int count = std::min (256, n - done); block.setSize (2, count, false, false, true); block.clear();
        for (int i = 0; stimulus && i < count && done + i < 12000; ++i) {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            const float x = 0.4f * (2.0f * float(seed >> 8) / 16777216.0f - 1.0f);
            block.setSample (0, i, x); block.setSample (1, i, x);
        }
        p.processBlock (block, midi);
        for (int c = 0; c < 2; ++c) std::copy_n (block.getReadPointer(c), count, out.data() + c*n + done);
        done += count;
    }
    return out;
}
std::unique_ptr<FullReflectionReverbProcessor> processor (bool offline, float mix, bool targetGeometry = false) {
    auto p = std::make_unique<FullReflectionReverbProcessor>(); p->setNonRealtime (offline);
    set (*p, IDs::dryWet, 1); set (*p, IDs::earlyLateMix, mix); set (*p, IDs::randomizeIsm, 0);
    if (targetGeometry) { set (*p, IDs::roomWidth, 12); set (*p, IDs::srcX, 3); }
    return p;
}
double rms (const Samples& a) { double e=0;for(float x:a)e+=(double)x*x;return std::sqrt(e/std::max(size_t(1),a.size())); }
double maxAbs (const Samples& a) { double v=0; for(float x:a) v=std::max(v,std::abs((double)x));return v; }
double scaledError (const Samples& a,const Samples& b,double gain) { double e=0;for(size_t i=0;i<a.size();++i)e=std::max(e,std::abs((double)b[i]-gain*a[i]));return e; }
}

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    // No runDispatchLoop/runDispatchLoopUntil anywhere in this executable.
    // A geometry change must apply even in an offline host without a UI pump.
    auto changed=processor(true,0), fresh=processor(true,0,true);
    changed->prepareToPlay(48000,256); fresh->prepareToPlay(48000,256);
    render(*changed,4800,false);
    set(*changed,IDs::roomWidth,12);set(*changed,IDs::srcX,3);
    render(*changed,4800,false);render(*fresh,4800,false);
    const auto a=render(*changed,24000,true),b=render(*fresh,24000,true);
    const double err=scaledError(a,b,1);std::printf("offline geometry error %.9g, signal peak %.9g\n",err,maxAbs(b));
    expect(maxAbs(b)>1e-4 && err<1e-5*std::max(1.0,maxAbs(b)),"offline parameter geometry matches prepared target without message loop");
    changed->releaseResources();fresh->releaseResources();

    auto rt=processor(false,0);rt->prepareToPlay(48000,256);
    juce::AudioBuffer<float> block(2,256);juce::MidiBuffer midi;block.clear();
    // First dirty callback used to allocate/post an AsyncUpdater message.
    set(*rt,IDs::roomWidth,13);audioAllocations=0;countAudioAllocations=true;
    rt->processBlock(block,midi);countAudioAllocations=false;
    std::printf("RT process allocations after geometry request: %zu\n",audioAllocations);
    expect(audioAllocations==0,"realtime geometry request does not allocate in processBlock");
    bool geometryApplied = false;
    for (int attempt = 0; attempt < 500 && ! geometryApplied; ++attempt) {
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
        block.clear(); rt->processBlock (block, midi);
        geometryApplied = std::abs (rt->lateFdnConfig().roomMean - 20.0f / 3.0f) < .001f;
    }
    expect (geometryApplied, "realtime worker applies geometry without message loop");
    // Exercise stop/join/reprepare while requests may still be pending.
    for(int i=0;i<6;++i){set(*rt,IDs::roomWidth,float(8+i));rt->releaseResources();rt->prepareToPlay(44100+(i%2)*3900,256);}
    rt->releaseResources();expect(true,"pending worker lifecycle release/reprepare completed");

    auto tail=processor(true,.7f);set(*tail,IDs::rt60,8);set(*tail,IDs::t60Lo,1.5f);set(*tail,IDs::t60Hi,1.5f);set(*tail,IDs::preDelay,100);
    const double neutralTail=tail->getTailLengthSeconds();
    for(auto id:{IDs::matL,IDs::matR,IDs::matF,IDs::matB,IDs::matFloor,IDs::matCeil})set(*tail,id,(float)fr::FaceMaterial::Glass);
    const double glassTail=tail->getTailLengthSeconds();std::printf("host tail neutral %.6f s glass %.6f s\n",neutralTail,glassTail);
    expect(neutralTail>=12.1,"host tail includes host T60 ratio and predelay");
    expect(glassTail>neutralTail && glassTail>=12.72+.1,"host tail includes longest glass material ratio");
    set(*tail,IDs::preDelay,0);expect(std::abs(glassTail-tail->getTailLengthSeconds()-.1)<1e-5,"host tail explicitly tracks predelay");

    {
        auto handoff=processor(true,.7f);
        set(*handoff,IDs::roomWidth,12);set(*handoff,IDs::roomDepth,6);set(*handoff,IDs::roomHeight,4);
        handoff->prepareToPlay(48000,256);render(*handoff,4800,false);
        set(*handoff,IDs::rt60,.6f);render(*handoff,256,false);
        fr::IsmConfig cfg;cfg.lx=12;cfg.ly=6;cfg.lz=4;cfg.randomize=false;
        cfg.scatter=fr::kDefaultScatter;cfg.rt60=.6f;cfg.ceilingFocus=.5f;
        const auto taps=fr::ImageSourceEngine::buildTaps(cfg);
        const float expected=fr::handoffGainFromEdr(taps.lateHandoffSeconds+.5f*taps.fadeSeconds,taps.handoffBandEnergy,.6f);
        const float actual=handoff->lateFdnConfig().handoffGain;
        std::printf("room fade %.6f s, late-knob handoff gain expected %.9g actual %.9g\n",taps.fadeSeconds,expected,actual);
        expect(std::abs(actual-expected)<1e-6f,"late-knob handoff gain uses room-dependent fade midpoint");
    }

    // +12 dB is a gain-control contract, not a limiter/headroom ceiling.
    // Measure peak honestly and require sample-wise linearity, both isolated
    // buses and their combined wet output, at the prepared settled settings.
    const double gain=std::pow(10.0,12.0/20.0);
    // Independent precision check: moving a gain across the existing float
    // 25 Hz IIR is mathematically linear but not numerically bit-identical.
    // Keep the test about gain accuracy (0.01 dB) and a -60 dB peak-referenced
    // waveform residual, rather than accidentally testing float associativity.
    {
        fr::WetHighpass hp; hp.setSampleRate(48000);
        fr::WetHighpass::State sa, sb;
        Samples reference(48000), before(48000);
        uint32_t seed=0x1234abcdu;
        for(int i=0;i<48000;++i) {
            seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
            const float x=i<12000 ? .4f*(2.f*float(seed>>8)/16777216.f-1.f) : 0.f;
            reference[(size_t)i]=hp.tick(sa,x);
            before[(size_t)i]=hp.tick(sb,x*(float)gain);
        }
        const double residual=scaledError(reference,before,gain)/std::max(1.0,gain*maxAbs(reference));
        const double dbError=20.0*std::log10(rms(before)/(gain*rms(reference)));
        std::printf("isolated float wet HP gain residual %.9g, RMS gain error %.9g dB\n",residual,dbError);
        expect(residual<1e-3 && std::abs(dbError)<.01,"float wet high-pass reference meets numerical gain tolerance");
    }
    for(float mix:{0.0f,.7f,1.0f}) {
        auto base=processor(true,mix),levels=processor(true,mix),output=processor(true,mix);
        set(*levels,IDs::earlyLevel,12);set(*levels,IDs::lateLevel,12);set(*output,IDs::outputGain,12);
        base->prepareToPlay(48000,256);levels->prepareToPlay(48000,256);output->prepareToPlay(48000,256);
        render(*base,4800,false);render(*levels,4800,false);render(*output,4800,false);
        const auto x=render(*base,48000,true),y=render(*levels,48000,true),z=render(*output,48000,true);
        const double ey=scaledError(x,y,gain),ez=scaledError(x,z,gain),scale=std::max(1.0,gain*maxAbs(x));
        bool finite=true;for(float v:y)finite&=std::isfinite(v);for(float v:z)finite&=std::isfinite(v);
        std::printf("mix %.2f peaks base %.6f bus+12 %.6f output+12 %.6f errors %.9g %.9g\n",mix,maxAbs(x),maxAbs(y),maxAbs(z),ey,ez);
        const double busDbError=20.0*std::log10(rms(y)/(gain*rms(x)));
        std::printf("bus RMS gain error %.9g dB, peak-normalized residual %.9g\n",busDbError,ey/scale);
        expect(finite && ey<1e-3*scale && std::abs(busDbError)<.01,"Early/Late +12 dB preserves gain within float IIR tolerance without limiter");
        expect(finite && ez<2e-5*scale,"Output +12 dB preserves linearity without limiter");
    }
    return failures ? 1 : 0;
}
