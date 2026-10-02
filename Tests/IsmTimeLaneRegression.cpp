// Byte-exact stereo/speaker ISM grain and time-lane regression. No JUCE or golden binary required.
// Compile this same file with the frozen scalar and candidate engine, pass a
// dump path to each executable, then compare the complete files byte for byte.
// Static cases additionally compare all block partitions inside each binary.
// Fade cases deliberately retain callback boundaries: adoption is block based.
#include "ImageSourceEngine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace {
thread_local bool inCallback = false;
uint64_t callbackAllocations = 0;
void noteAllocation() noexcept { if (inCallback) ++callbackAllocations; }
}
void* operator new (std::size_t n) { noteAllocation(); if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { return ::operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void* operator new (std::size_t n, std::align_val_t a) { noteAllocation(); void* p = nullptr; if (posix_memalign (&p, (std::size_t) a, n ? n : 1) == 0) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n, std::align_val_t a) { return ::operator new (n, a); }
void operator delete (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { std::free (p); }

namespace {
using Samples = std::vector<float>;
constexpr int channels = 8, guard = 16;
constexpr float sentinel = -12345.625f;
int failures = 0, records = 0;
uint64_t dumpOffset = 0, sampleTotal = 0;
std::FILE* dump = nullptr;
const char* channelNames[] = { "specL", "specR", "diffL", "diffR", "lateL", "lateR", "listenL", "listenR" };

void check (bool yes, const std::string& what)
{
    if (!yes) { std::fprintf (stderr, "FAIL %s\n", what.c_str()); ++failures; }
}
uint32_t bits (float f) { uint32_t u; std::memcpy (&u, &f, sizeof u); return u; }
bool exact (const Samples& a, const Samples& b, const std::string& label)
{
    if (a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof(float)) == 0) return true;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
        if (bits(a[i]) != bits(b[i])) { std::fprintf (stderr, "MISMATCH %s flat_sample=%zu %08x != %08x\n", label.c_str(), i, bits(a[i]), bits(b[i])); break; }
    check (false, label); return false;
}
void record (const std::string& name, const Samples& data, int nCh = channels)
{
    uint64_t hash = 1469598103934665603ULL;
    for (float x : data) { hash ^= bits (x); hash *= 1099511628211ULL; }
    std::printf ("%s\t%llu\t%zu\t%d\t%016llx\n", name.c_str(), (unsigned long long) dumpOffset,
                 data.size(), nCh, (unsigned long long) hash);
    if (dump) check (std::fwrite (data.data(), sizeof(float), data.size(), dump) == data.size(), "write dump");
    dumpOffset += data.size() * sizeof(float); sampleTotal += data.size(); ++records;
}
Samples input (int n)
{
    Samples v ((size_t) n); uint32_t seed = 0x49a31d7bu;
    for (int i = 0; i < n; ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        v[(size_t)i] = ((float)(seed >> 8) * (1.f / 16777216.f) - .5f) * .25f;
        if (i % 251 == 0) v[(size_t)i] = (i % 502 == 0 ? .875f : -.875f);
        if (i % 97 == 0) v[(size_t)i] = 0.f;
    }
    return v;
}
int ringSize (float fs) { return fr::nextPowerOfTwo ((int) std::ceil (.25f * fs) + 8); }
fr::IsmBuildResult synthetic (float fs, int count, int tag, bool clamps, int preparedRing = 0)
{
    fr::IsmBuildResult bank; bank.count = count;
    const int ring = preparedRing > 0 ? preparedRing : ringSize (fs);
    for (int i = 0; i < count; ++i)
    {
        auto& t = bank.taps[(size_t)i];
        float d = 1.f + float ((i * 47 + tag * 31) % 769) + .371f;
        if (clamps) { const float ds[] = { 1.f, 1.25f, 2.f, 3.75f, float(ring - 10) + .2f, float(ring - 7), float(ring - 1), float(ring + 37), 511.9f }; d = ds[i % 9]; }
        fr::packLagrange3 (d, t.delayIntL, t.hL); fr::packLagrange3 (d + (i % 3 == 0 ? .013f : 2.379f), t.delayIntR, t.hR);
        t.delaySeconds = d / fs; t.order = i % 8;
        t.gainL = (i % 2 == 0 ? 1.f : -.7f) * (.1f + float((i * 17 + tag) % 37) / 100.f) / float(std::max(1, count));
        t.gainR = t.gainL * (.83f + .02f * float(i % 5));
        t.diffGainL = t.gainL * .31f; t.diffGainR = t.gainR * .21f;
        t.lateGainL = t.gainL * .13f; t.lateGainR = t.gainR * .17f;
        const auto a = fr::airFilterFromDistance (float ((i * 19 + tag) % 91), fs, i % 4 == 0 ? 0.f : .0012f);
        const auto b = fr::airFilterFromDistance (float ((i * 23 + tag + 3) % 111), fs, i % 5 == 0 ? 0.f : .0012f);
        t.airPoleL = a.pole; t.airPoleR = b.pole; t.airShelfL = a.shelf; t.airShelfR = b.shelf;
    }
    return bank;
}
fr::IsmBuildResult geometry (float fs, int variant, fr::ImmersiveLayout layout = fr::ImmersiveLayout::stereo)
{
    fr::IsmConfig cfg; cfg.sampleRate = fs; cfg.immersive = layout; cfg.lx = 6; cfg.ly = 4; cfg.lz = 3;
    cfg.src = { variant == 1 ? 3.5f : 2.5f, 1.f, 1.6f }; cfg.lis = {3.f, 3.f, 1.6f};
    cfg.order = 3; cfg.scatter = .3f; cfg.randomize = true; cfg.rt60 = 3.2f;
    cfg.perWallExplicit = true; cfg.wallBeta.fill(.98f);
    if (variant == 2) { cfg.src = { .31f, 2.7f, .8f }; cfg.lis = { 4.8f, .45f, 2.1f }; cfg.perWallExplicit = true; cfg.wallBeta = {{.31f,.87f,.53f,.99f,.7f,.41f}}; }
    if (variant == 3) { cfg.src = { 5.69f, 2.7f, .8f }; cfg.lis = { 1.2f, .45f, 2.1f }; cfg.perWallExplicit = true; cfg.wallBeta = {{.87f,.31f,.53f,.99f,.7f,.41f}}; }
    if (variant == 4) { cfg.order = 0; cfg.includeDirect = true; cfg.scatter = 0.f; cfg.randomize = false; cfg.airAbsorption = 0.f; }
    if (variant == 5) { cfg.order = 7; cfg.scatter = 1.f; cfg.randomize = false; cfg.beta = .999f; cfg.wallBeta.fill(.999f); }
    return fr::ImageSourceEngine::buildTaps (cfg);
}
int nextBlock (int block, int sequence)
{
    static constexpr int irregular[] = { 1, 5, 2, 257, 3, 64, 7, 4, 128, 11, 256, 19 };
    return block > 0 ? block : irregular[sequence % 12];
}
struct Buffer
{
    int n; Samples v;
    explicit Buffer (int count) : n(count), v((size_t)count + guard * 2, sentinel) {}
    float* ptr() { return v.data() + guard; }
    bool intact() const { for (int i = 0; i < guard; ++i) if (v[(size_t)i] != sentinel || v[(size_t)(guard+n+i)] != sentinel) return false; return true; }
};
void callback (fr::ImageSourceEngine& e, const float* in, std::array<float*,channels> p, int n, bool adopt = true)
{
    inCallback = true;
    e.process (in, p[0], p[1], p[2], p[3], p[4], p[5], n, p[6], p[7], adopt);
    inCallback = false;
}
Samples render (float fs, const fr::IsmBuildResult& bank, int n, int block,
                int mode = 0, const fr::IsmBuildResult* second = nullptr,
                const fr::IsmBuildResult* third = nullptr)
{
    auto e = std::make_unique<fr::ImageSourceEngine>(); e->prepare (fs, .25f); e->publish (bank);
    Samples in = input(n), result((size_t)n * channels);
    std::vector<Buffer> out; for (int c = 0; c < channels; ++c) out.emplace_back(n);
    const int fade = (int) std::lround (.020 * fs);
    std::vector<int> events;
    if (mode == 1 || mode == 3) events = {257, 271, 290, 257+fade+17, 257+fade+31};
    if (mode == 4) events = {257, 311, 487, 523, 1301, 1553};
    int event = 0, sequence = 0;
    for (int at = 0; at < n;)
    {
        if (event < (int)events.size() && at == events[(size_t)event])
        {
            if (mode == 4)
            {
                if (event == 1 || event == 4) e->reset();
                else if (event == 3) { e->prepare(fs, .25f); e->publish(bank); }
                else e->publish(event % 2 == 0 ? *second : *third);
            }
            else e->publish(event % 3 == 0 ? *second : (event % 3 == 1 ? *third : bank));
            ++event;
        }
        int count = std::min(nextBlock(block, sequence++), n-at);
        if (event < (int)events.size()) count = std::min(count, events[(size_t)event]-at);
        std::array<float*,channels> p; for (int c = 0; c < channels; ++c) p[(size_t)c] = out[(size_t)c].ptr()+at;
        if (mode == 2)
        {
            // All 64 combinations, including a right-only optional bus. Null
            // buses must retain sentinels; existing left-gated behavior is kept.
            count = std::min(count, 64-at%64); const unsigned mask = unsigned(at/64) & 63u;
            for (int c = 2; c < channels; ++c) if ((mask & (1u << (c-2))) == 0) p[(size_t)c] = nullptr;
        }
        callback(*e, in.data()+at, p, count, mode != 3);
        if (mode == 3 && (sequence % 7 == 0)) { inCallback = true; e->adoptPendingGeometry(); inCallback = false; }
        at += count;
    }
    for (int c = 0; c < channels; ++c)
    {
        check(out[(size_t)c].intact(), "output guards");
        std::copy_n(out[(size_t)c].ptr(), n, result.data()+(size_t)c*n);
    }
    for (float x : result) if (!std::isfinite(x)) { check(false, "finite output"); break; }
    return result;
}
void aliasCases (float fs)
{
    constexpr int n = 4099, stride = n+32;
    const auto bank = synthetic(fs, 9, 1, false), second = synthetic(fs, 13, 2, false);
    // The API makes no alias promise. These cases characterize compatibility
    // with the scalar implementation; no cross-partition assertion is made.
    for (int bus = 0; bus < channels; ++bus) for (int shift : {-3,-2,-1,0,1,2,3})
    {
        Samples arena((size_t)stride*(channels+1), sentinel); const auto src = input(n);
        float* in = arena.data()+8; std::copy(src.begin(),src.end(),in);
        std::array<float*,channels> p; for (int c = 0; c < channels; ++c) p[(size_t)c] = arena.data()+(c+1)*stride+8;
        p[(size_t)bus] = in+shift;
        auto e = std::make_unique<fr::ImageSourceEngine>(); e->prepare(fs,.25f); e->publish(bank);
        for (int at = 0; at < n;)
        {
            const int count=std::min(at == 0 ? 257 : 128,n-at);
            if(at==257)e->publish(second);
            auto q=p;for(auto& x:q)x+=at;callback(*e,in+at,q,count);at+=count;
        }
        record("alias-input-fs"+std::to_string((int)fs)+"-bus"+std::to_string(bus)+"-shift"+std::to_string(shift), arena, 1);
    }
    for (int shift : {-3,-2,-1,0,1,2,3})
    {
        Samples arena((size_t)stride*(channels+1),sentinel); const auto in=input(n);
        std::array<float*,channels> p;for(int c=0;c<channels;++c)p[(size_t)c]=arena.data()+c*stride+8;
        p[1]=p[0]+shift;p[6]=p[0];p[7]=p[0]-shift;
        auto e=std::make_unique<fr::ImageSourceEngine>();e->prepare(fs,.25f);e->publish(bank);
        for(int at=0;at<n;){int count=std::min(257,n-at);auto q=p;for(auto& x:q)x+=at;callback(*e,in.data()+at,q,count);at+=count;}
        record("alias-outputs-fs"+std::to_string((int)fs)+"-shift"+std::to_string(shift),arena,1);
    }
}
// The grain cache is shared by stereo and speaker/HOA rendering. Use all
// routed channels, coherent/listening fields, and independently null buses.
void panSynthetic (fr::IsmBuildResult& bank)
{
    for (int t = 0; t < bank.count; ++t)
        for (int k = 0; k < fr::kMaxHoaChannels; ++k)
        {
            bank.taps[(size_t)t].spkIndex[k] = (uint8_t)((t + k) % fr::kMaxSpeakers);
            bank.taps[(size_t)t].spkGain[k] = bank.taps[(size_t)t].gainL * (k % 2 ? -.23f : .31f);
        }
}
Samples renderSpeakerEngine (fr::ImageSourceEngine& e, int n, int block, int nCh,
                             int mode = 0, const fr::IsmBuildResult* a = nullptr,
                             const fr::IsmBuildResult* b = nullptr)
{
    const int streams = nCh * 2 + 3;
    Samples in = input(n), result((size_t)n * streams);
    std::vector<Buffer> out; for (int c = 0; c < streams; ++c) out.emplace_back(n);
    int sequence = 0, event = 0;
    const int events[] = {257, 271, 290, 311, 487, 523, 1301, 1553};
    for (int at = 0; at < n;)
    {
        if (mode == 3 && event < 8 && at == events[event])
        {
            if (event == 3 || event == 6) e.reset();
            else e.publish(event % 2 ? *a : *b);
            ++event;
        }
        int count = std::min(nextBlock(block, sequence++), n-at);
        if (mode == 3 && event < 8) count = std::min(count, events[event]-at);
        std::array<float*,fr::kMaxSpeakers> p {}, q {};
        for (int c = 0; c < nCh; ++c) { p[(size_t)c]=out[(size_t)c].ptr()+at; q[(size_t)c]=out[(size_t)(nCh+c)].ptr()+at; }
        float* d = out[(size_t)(2*nCh)].ptr()+at;
        float* l = out[(size_t)(2*nCh+1)].ptr()+at;
        float* er = out[(size_t)(2*nCh+2)].ptr()+at;
        bool cluster = mode != 1;
        if (mode == 2)
        {
            count = std::min(count,64-at%64); const unsigned mask = unsigned(at/64)&31u;
            if (!(mask&1u)) d=nullptr; if (!(mask&2u)) l=nullptr; if (!(mask&4u)) er=nullptr;
            cluster = (mask&8u) != 0;
            for (int c = 0; c < nCh; ++c) if ((unsigned(c)+mask)%3 == 0) p[(size_t)c]=nullptr;
            for (int c = 0; c < nCh; ++c) if ((unsigned(c)+mask)%4 == 0) q[(size_t)c]=nullptr;
        }
        inCallback=true;
        e.processSpeakers(in.data()+at,p.data(),nCh,d,l,count,er,cluster?q.data():nullptr);
        inCallback=false;
        at+=count;
    }
    for (int c = 0; c < streams; ++c)
    {
        check(out[(size_t)c].intact(),"speaker output guards");
        std::copy_n(out[(size_t)c].ptr(),n,result.data()+(size_t)c*n);
    }
    for (float x : result) if (!std::isfinite(x)) { check(false,"finite speaker output"); break; }
    return result;
}
Samples renderSpeakers (float fs, const fr::IsmBuildResult& bank, int n, int block, int mode = 0,
                        const fr::IsmBuildResult* second = nullptr, const fr::IsmBuildResult* third = nullptr)
{
    auto e=std::make_unique<fr::ImageSourceEngine>();e->prepare(fs,.25f);e->publish(bank);
    return renderSpeakerEngine(*e,n,block,fr::kMaxSpeakers,mode,second,third);
}
void speakerCases (float fs)
{
    for (auto layout : {fr::ImmersiveLayout::atmos916,fr::ImmersiveLayout::itu916,fr::ImmersiveLayout::auro131,
                        fr::ImmersiveLayout::foa,fr::ImmersiveLayout::hoa2,fr::ImmersiveLayout::hoa3})
    {
        const auto bank=geometry(fs,0,layout);
        const auto scalar=renderSpeakers(fs,bank,4099,1);
        for (int block : {1,7,0})
        {
            const auto data=block==1?scalar:renderSpeakers(fs,bank,4099,block);
            const auto name="speaker-static-fs"+std::to_string((int)fs)+"-layout"+std::to_string((int)layout)+"-block"+std::to_string(block);
            exact(scalar,data,name);record(name,data,fr::kMaxSpeakers*2+3);
        }
    }
    auto bank=synthetic(fs,18,5,true),second=synthetic(fs,31,2,false),third=synthetic(fs,9,3,true);
    panSynthetic(bank);panSynthetic(second);panSynthetic(third);
    const int n=ringSize(fs)+53;
    const auto scalar=renderSpeakers(fs,bank,n,1),batch=renderSpeakers(fs,bank,n,7);
    exact(scalar,batch,"speaker clamped ring partition");
    record("speaker-clamped-ring-fs"+std::to_string((int)fs),batch,fr::kMaxSpeakers*2+3);
    for (int block : {1,7,0}) for (int mode : {1,2,3})
        record("speaker-dynamic-fs"+std::to_string((int)fs)+"-mode"+std::to_string(mode)+"-block"+std::to_string(block),
               renderSpeakers(fs,bank,(int)std::lround(.060*fs)+1027,block,mode,&second,&third),fr::kMaxSpeakers*2+3);
    auto maximum=synthetic(fs,fr::IsmBuildResult::kMaxTaps,7,false);panSynthetic(maximum);
    record("speaker-maximum-fs"+std::to_string((int)fs),renderSpeakers(fs,maximum,257,7),fr::kMaxSpeakers*2+3);
    record("speaker-empty-fs"+std::to_string((int)fs),renderSpeakers(fs,synthetic(fs,0,0,false),257,7),fr::kMaxSpeakers*2+3);
}
void reprepareCases (float fs)
{
    // Bank slot reuse must rebuild effective offsets after a new ring size or
    // rate. Long delays exceed int16 range; relative offsets must not overflow.
    for (bool speakers : {false,true})
    {
        auto e=std::make_unique<fr::ImageSourceEngine>();
        auto retained=std::make_unique<fr::IsmBuildResult>();
        for (int stage = 0; stage < 4; ++stage)
        {
            const float rate=stage==2?fs*2.f:fs;
            const float seconds=stage==2?.625f:.25f;
            const int ring=fr::nextPowerOfTwo((int)std::ceil(seconds*rate)+8);
            if (stage!=1) e->prepare(rate,seconds);
            auto bank=stage==3?*retained:synthetic(rate,18,stage+4,true,ring);panSynthetic(bank);
            // packLagrange3 clamps these, so assign them after packing to reach
            // the runtime base clamp with nontrivial interpolation/filter state.
            bank.taps[0].delayIntL=-17;bank.taps[0].delayIntR=0;
            bank.taps[1].delayIntL=0;bank.taps[1].delayIntR=-9;
            if(stage==2)*retained=bank;
            auto superseded=synthetic(rate,9,stage+3,true,ring);panSynthetic(superseded);
            // Exercise producer slot reuse and replacement both before first
            // adoption and with a pending bank across reset.
            for(int k=0;k<5;++k)e->publish(k%2?bank:superseded);
            e->publish(bank);
            if(stage==1)e->reset();
            const int n=stage==1?2051:ring+53;
            Samples data;
            if(speakers) data=renderSpeakerEngine(*e,n,0,4);
            else
            {
                const auto in=input(n);data.assign((size_t)n*channels,sentinel);
                int sequence=0;
                for(int at=0;at<n;)
                {
                    const int count=std::min(nextBlock(0,sequence++),n-at);
                    std::array<float*,channels> p;
                    for(int c=0;c<channels;++c)p[(size_t)c]=data.data()+(size_t)c*n+at;
                    callback(*e,in.data()+at,p,count);at+=count;
                }
            }
            record("reprepare-fs"+std::to_string((int)fs)+"-speakers"+std::to_string(speakers)+"-stage"+std::to_string(stage),data,speakers?11:channels);
        }
    }
}
void invalidAndZeroCalls(float fs)
{
    auto e=std::make_unique<fr::ImageSourceEngine>(); Samples in=input(17),out(17*channels,sentinel);
    std::array<float*,channels> p;for(int c=0;c<channels;++c)p[(size_t)c]=out.data()+c*17;
    callback(*e,in.data(),p,17);check(std::all_of(out.begin(),out.end(),[](float x){return x==sentinel;}),"unprepared leaves outputs");
    e->prepare(fs,.25f); const auto b=synthetic(fs,9,1,false);e->publish(b);
    const double before=e->debugHeardBankStamp(); callback(*e,in.data(),p,0);
    check(e->debugHeardBankStamp()!=before,"zero callback adopts geometry");
    fr::ImageSourceEngine::PublishedMetadata meta; check(e->readPublishedMetadata(meta)&&meta.count==b.count,"zero callback retains published metadata");
    callback(*e,nullptr,p,17);
    auto q=p;q[0]=nullptr;callback(*e,in.data(),q,17);q=p;q[1]=nullptr;callback(*e,in.data(),q,17);
    check(std::all_of(out.begin(),out.end(),[](float x){return x==sentinel;}),"zero/null required inputs leave outputs");
    callback(*e,in.data(),p,17);record("zero-null-fs"+std::to_string((int)fs),out);
}
}

int main(int argc,char** argv)
{
    if(argc>1){dump=std::fopen(argv[1],"wb");if(!dump){std::perror("dump");return 2;}}
    for(float fs:{44100.f,48000.f,96000.f})
    {
        std::vector<fr::IsmBuildResult> banks;
        for(int variant=0;variant<6;++variant)banks.push_back(geometry(fs,variant));
        banks.push_back(synthetic(fs,9,1,true));banks.push_back(synthetic(fs,0,1,false));
        const auto second=synthetic(fs,17,2,false),third=synthetic(fs,31,3,false);
        for(int which=0;which<(int)banks.size();++which)
        {
            const int n=which==6?ringSize(fs)+53:4099;
            const auto reference=render(fs,banks[(size_t)which],n,1);
            for(int block:{1,2,3,4,5,7,64,128,256,0})
            {
                const auto name="static-fs"+std::to_string((int)fs)+"-bank"+std::to_string(which)+"-block"+std::to_string(block);
                const auto data=block==1?reference:render(fs,banks[(size_t)which],n,block);
                exact(reference,data,name);record(name,data);
            }
        }
        for(int block:{1,2,3,4,5,7,64,128,256,0})for(int mode:{1,2,3,4})
        {
            const int n=mode==2?4096:(int)std::lround(.060*fs)+1027;
            const auto data=render(fs,banks[0],n,block,mode,&second,&third);
            record("dynamic-fs"+std::to_string((int)fs)+"-mode"+std::to_string(mode)+"-block"+std::to_string(block),data);
        }
        const auto maximum=synthetic(fs,fr::IsmBuildResult::kMaxTaps,7,false);
        const auto maxScalar=render(fs,maximum,1027,1),maxBatch=render(fs,maximum,1027,7);
        exact(maxScalar,maxBatch,"maximum taps partition");record("maximum-taps-fs"+std::to_string((int)fs),maxBatch);
        for(int block:{ringSize(fs)+17,0})
            record("long-callback-fs"+std::to_string((int)fs)+"-block"+std::to_string(block),render(fs,banks[6],2*ringSize(fs)+39,block,1,&second,&third));
        aliasCases(fs);invalidAndZeroCalls(fs);speakerCases(fs);reprepareCases(fs);
    }
    reprepareCases(22050.f);
    check(callbackAllocations==0,"callback allocations");
    if(dump)check(std::fclose(dump)==0,"close dump");
    std::fprintf(stderr,"records=%d samples=%llu callback_allocations=%llu failures=%d\n",records,(unsigned long long)sampleTotal,(unsigned long long)callbackAllocations,failures);
    return failures?1:0;
}
