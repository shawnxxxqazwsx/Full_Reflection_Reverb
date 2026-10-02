#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>
#include "FdnReverb.h"

static thread_local bool watchAlloc = false;
static thread_local size_t allocations = 0;
void* operator new(std::size_t n) {
    if (watchAlloc) ++allocations;
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

static const char* pathName(int path) {
    return path == 0 ? "mono" : path == 1 ? "mid_to_side"
        : path == 2 ? "speaker16" : path == 3 ? "mono_hoa16" : "mimo_hoa16";
}
static int blockLength(int block, int step) {
    constexpr int irregular[] = {1,17,63,127,256,511,1024,7};
    return block > 0 ? block : irregular[step % 8];
}
struct Render {
    std::vector<float> samples;
    bool finite = true;
    size_t allocations = 0;
};
static Render render(int path, int fs, int block, bool automated, int corner = 0, bool explicitAdoption = false) {
    auto f = std::make_unique<fr::FdnReverb>();
    fr::FdnConfig c;
    c.sampleRate = float(fs);
    c.rt60 = corner ? 8.f : .3f;
    c.roomMean = corner ? 24.f : 1.5f;
    c.modulation = corner ? 1.f : 0.f;
    c.lateWidth = corner ? 1.6f : .5f;
    c.hfDamping = corner ? 0.f : 1.f;
    c.takeoverSeconds = .032f;
    f->prepare(fs);
    f->setConfig(c);
    f->applyRoomScale(c);
    const int channels = path < 2 ? 2 : 16;
    std::array<float,256> weights {};
    for (int ch = 0; ch < 16; ++ch)
        for (int i = 0; i < 16; ++i)
            weights[ch*16+i] = __builtin_parity(unsigned(ch & i)) ? -.25f : .25f;
    if (path >= 2) {
        f->setSurroundDecode(weights.data(),16,path == 2 ? 3 : -1);
        f->setLateWidthAmbisonic(path >= 3);
    }
    if (path == 4) f->setSurroundEncode(weights.data(),16);
    const int length = fs / 2;
    const int inputChannels = path == 4 ? 16 : 1;
    std::vector<std::vector<float>> input(inputChannels,std::vector<float>(length));
    for (int ch = 0; ch < inputChannels; ++ch) {
        unsigned state = 12345u + unsigned(ch) * 1307u;
        for (int n = 0; n < length; ++n) {
            state = state * 1664525u + 1013904223u;
            input[ch][n] = (float(int(state >> 8)) - 8388608.f) / 8388608.f * .03f;
        }
    }
    std::vector<std::vector<float>> output(channels,std::vector<float>(1024));
    Render result;
    result.samples.resize(size_t(length) * channels);
    const int first = fs/8;
    const std::array<int,4> events {first,first+int(.007f*fs),fs/3,fs/3+int(.007f*fs)};
    int event = 0;
    size_t before = allocations;
    watchAlloc = true;
    for (int sample = 0, step = 0; sample < length; ++step) {
        if (automated && event < int(events.size()) && sample == events[event]) {
            if (event < 2) {
                c.rt60 = event == 0 ? 8.f : .3f;
                c.roomMean = event == 0 ? 24.f : 1.5f;
                c.handoffSeconds = event == 0 ? .2f : .07f;
            } else {
                c.predelaySeconds = .12f + (event == 3 ? .25f/fs : 0.f);
            }
            f->setConfig(c);
            f->applyRoomScale(c);
            ++event;
        }
        int count = std::min(blockLength(block,step),length-sample);
        if (automated && event < int(events.size())) count = std::min(count,events[event]-sample);
        const float* ins[16] {};
        float* outs[16] {};
        for (int ch = 0; ch < inputChannels; ++ch) ins[ch] = input[ch].data()+sample;
        for (int ch = 0; ch < channels; ++ch) outs[ch] = output[ch].data();
        if (explicitAdoption) f->adoptPendingGeometry();
        if (path == 0) f->process(ins[0],outs[0],outs[1],count,!explicitAdoption);
        else if (path == 1) f->processMidToSide(ins[0],outs[0],outs[1],count,!explicitAdoption);
        else if (path == 4) f->processSurroundMimo(ins,16,outs,16,count);
        else f->processSurround(ins[0],outs,16,count);
        for (int n = 0; n < count; ++n)
            for (int ch = 0; ch < channels; ++ch) {
                result.samples[size_t(sample+n)*channels+ch] = output[ch][n];
                result.finite = result.finite && std::isfinite(output[ch][n]);
            }
        sample += count;
    }
    watchAlloc = false;
    result.allocations = allocations - before;
    return result;
}
static bool equal(const Render& a, const Render& b) {
    return a.samples.size() == b.samples.size()
        && std::memcmp(a.samples.data(),b.samples.data(),a.samples.size()*sizeof(float)) == 0;
}
int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "checks";
    int failures = 0;
    if (mode == "static") {
        FILE* file = std::fopen(argc > 2 ? argv[2] : "static.f32","wb");
        if (!file) return 2;
        for (int fs : {44100,48000,96000}) for (int path = 0; path < 5; ++path) for (int corner : {0,1}) {
            auto r = render(path,fs,256,false,corner);
            failures += !r.finite || r.allocations != 0;
            std::fwrite(r.samples.data(),sizeof(float),r.samples.size(),file);
            std::printf("{\"test\":\"static\",\"path\":\"%s\",\"fs\":%d,\"corner\":%d,\"finite\":%d,\"allocations\":%zu}\n",pathName(path),fs,corner,r.finite,r.allocations);
        }
        std::fclose(file);
    } else {
        for (int fs : {44100,48000,96000}) for (int path = 0; path < 5; ++path) {
            auto reference = render(path,fs,256,true);
            for (int block : {64,1024,-1}) {
                auto r = render(path,fs,block,true);
                const bool exact = equal(reference,r);
                failures += !exact || !r.finite || r.allocations != 0;
                std::printf("{\"test\":\"automation_partition\",\"path\":\"%s\",\"fs\":%d,\"block\":%d,\"bit_exact\":%d,\"finite\":%d,\"allocations\":%zu}\n",pathName(path),fs,block,exact,r.finite,r.allocations);
            }
            if (path < 2) {
                auto explicitResult = render(path,fs,256,true,0,true);
                const bool exact = equal(reference,explicitResult);
                failures += !exact;
                std::printf("{\"test\":\"legacy_explicit_adoption\",\"path\":\"%s\",\"fs\":%d,\"bit_exact\":%d}\n",pathName(path),fs,exact);
            }
        }
    }
    return failures ? 1 : 0;
}
