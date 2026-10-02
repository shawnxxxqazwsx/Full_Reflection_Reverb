#include "MultiSourceRoom.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <vector>

namespace { thread_local bool countAlloc = false; std::atomic<unsigned long long> allocations {0}, bytes {0}; }
void* operator new (std::size_t n) { if (void* p = std::malloc (n)) { if (countAlloc) { ++allocations; bytes += n; } return p; } throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { return ::operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
namespace {
int failures = 0;
using Audio = std::vector<float>;
struct Result { Audio erL, erR, lateL, lateR; std::size_t tankBytes = 0, totalBytes = 0; };
void check (bool ok, const char* label, double value = 0) { std::printf ("%s %s %.12g\n", ok ? "PASS" : "FAIL", label, value); if (! ok) ++failures; }
double energy (const Audio& x, size_t begin = 0, size_t end = size_t(-1))
{ double e = 0; for (size_t i = begin; i < std::min (end, x.size()); ++i) e += double (x[i]) * x[i]; return e; }
double rel (const Audio& x, const Audio& y) { double e = 0; for (size_t i = 0; i < x.size(); ++i) { double d = double (x[i]) - y[i]; e += d*d; } return std::sqrt (e/std::max (energy(y), 1.e-30)); }
fr::IsmConfig geometry (float fs) { fr::IsmConfig c; c.sampleRate = fs; c.lx=6;c.ly=4;c.lz=3;c.lis={3,3,1.6f};c.src={3,1,1.6f};c.order=2;c.randomize=false;c.scatter=0;c.rt60=.8f;return c; }
fr::FdnConfig late (float fs) { fr::FdnConfig c;c.sampleRate=fs;c.rt60=.8f;c.hfDamping=.35f;c.modulation=.3f;c.predelaySeconds=.008f;return c; }
Result render (int fs, const fr::MultiSourceScene& scene, const Audio& L, const Audio& R,
               int block = 127, bool randomize = false)
{
    auto room = std::make_unique<fr::MultiSourceRoom>();
    allocations = 0; bytes = 0; countAlloc = true; room->prepare (fs); countAlloc = false;
    Result result; result.totalBytes = size_t (bytes); result.tankBytes = room->allocatedTankBytes();
    auto c = geometry(float(fs));c.randomize=randomize;
    auto built = fr::MultiSourceRoom::buildScene(c,scene); room->setConfig(late(float(fs)));room->publish(*built,late(float(fs)));
    const size_t count=L.size();result.erL.resize(count);result.erR.resize(count);result.lateL.resize(count);result.lateR.resize(count);
    allocations=0; countAlloc=true;
    for (size_t pos=0;pos<count;) { int n=std::min(block,int(count-pos));room->process(L.data()+pos,R.data()+pos,result.erL.data()+pos,result.erR.data()+pos,result.lateL.data()+pos,result.lateR.data()+pos,n);pos+=size_t(n); }
    countAlloc=false;check(allocations==0,"no allocation in room process",double(allocations));
    bool finite=true;for(const auto* a:{&result.erL,&result.erR,&result.lateL,&result.lateR})for(float x:*a)finite=finite&&std::isfinite(x);
    check(finite,"all ER and late samples finite");return result;
}
void scalarReference (int fs)
{
    auto a=std::make_unique<fr::ComplexFdn>(),b=std::make_unique<fr::ComplexFdn>();a->prepare(fs);b->prepare(fs);
    auto c=late(float(fs));c.handoffBandEnergy=-1;c.handoffGain=.2f;c.takeoverSeconds=.02f;a->setConfig(c);b->setConfig(c);
    fr::ComplexFdn::SourceState source;b->prepareSource(source);b->setSourceHandoff(source,c.handoffSeconds,c.handoffBandEnergy,c.handoffGain,c.handoffFadeSeconds,c.takeoverSeconds);
    float steering[16];b->referenceInjection(steering);
    Audio in(size_t(fs),0.f),al(in.size()),ar(in.size()),bl(in.size()),br(in.size());in[0]=.2f;
    for(int i=0;i<fs;i+=113){int n=std::min(113,fs-i);a->process(in.data()+i,al.data()+i,ar.data()+i,n);fr::ComplexFdn::SourceInput s{in.data()+i,&source,steering};b->processSources(&s,1,bl.data()+i,br.data()+i,n);}
    check(std::max(rel(bl,al),rel(br,ar))<2.e-6,"multiport conditioner preserves recovered scalar reference",std::max(rel(bl,al),rel(br,ar)));
}
void coherentMirror (int fs, const fr::MultiSourceScene& scene, const Audio& input)
{
    auto built=fr::MultiSourceRoom::buildScene(geometry(float(fs)),scene);
    auto left=std::make_unique<fr::ImageSourceEngine>(),right=std::make_unique<fr::ImageSourceEngine>();
    left->prepare(fs,1.8f);right->prepare(fs,1.8f);
    left->publish(built->source[0].taps);right->publish(built->source[1].taps);
    const int n=fs/5;Audio ll(size_t(n),0.f),lr(ll),rl(ll),rr(ll);
    left->process(input.data(),ll.data(),lr.data(),n);right->process(input.data(),rl.data(),rr.data(),n);
    const double error=std::max(rel(ll,rr),rel(lr,rl));
    check(error<3.e-5,"symmetric geometry mirrors coherent physical ER",error);
    // Listening HF grains intentionally use independent ear seeds; exact
    // waveform reflection of that stochastic layer is not the ISM contract.
}
void sceneTests (int fs)
{
    const int count=int(fs*2.2);Audio L(size_t(count),0.f),R(L),anti(L);L[0]=R[0]=.1f;anti[0]=-.1f;
    auto scene=fr::MultiSourceScene::defaultStereo({3,1,1.6f});
    const auto mono=render(fs,scene,L,R),a=render(fs,scene,L,anti);
    const double antiEnergy=energy(a.lateL,size_t(fs*.15))+energy(a.lateR,size_t(fs*.15));
    check(antiEnergy>1.e-12,"separated antiphase survives in shared late tank",antiEnergy);
    const double ratio=antiEnergy/(energy(mono.lateL,size_t(fs*.15))+energy(mono.lateR,size_t(fs*.15)));
    check(ratio>1.e-4,"antiphase beats scalar L+R cancellation baseline",ratio);
    auto colocated=fr::MultiSourceScene::defaultStereo({3,1,1.6f},0);
    const auto cancel=render(fs,colocated,L,anti);
    check(energy(cancel.erL)+energy(cancel.erR)+energy(cancel.lateL)+energy(cancel.lateR)<1.e-25,"coincident opposite sources cancel physically");
    auto single=colocated;single.sources[0].gain=1;single.sources[1]={};
    const auto one=render(fs,single,L,R),two=render(fs,colocated,L,R);
    check(std::max({rel(one.erL,two.erL),rel(one.erR,two.erR),rel(one.lateL,two.lateL),rel(one.lateR,two.lateR)})<2.e-6,"two coincident half-gain sources equal one unit source");
    std::swap(scene.sources[0],scene.sources[1]);const auto perm=render(fs,scene,L,R,193);
    check(rel(perm.erL,mono.erL)==0&&rel(perm.erR,mono.erR)==0&&rel(perm.lateL,mono.lateL)==0&&rel(perm.lateR,mono.lateR)==0,"source permutation and static block partition exact");
    scene=fr::MultiSourceScene::defaultStereo({3,1,1.6f});auto ls=scene,rs=scene;ls.sources[1]={};rs.sources[0]={};
    const auto left=render(fs,ls,L,R),right=render(fs,rs,L,R);
    coherentMirror(fs,scene,L);
    Audio sumL(L.size()),sumR(L.size());for(size_t i=0;i<L.size();++i){sumL[i]=left.lateL[i]+right.lateL[i];sumR[i]=left.lateR[i]+right.lateR[i];}
    check(std::max(rel(sumL,mono.lateL),rel(sumR,mono.lateR))<4.e-5,"shared tank obeys source superposition",std::max(rel(sumL,mono.lateL),rel(sumR,mono.lateR)));
    check(one.tankBytes==two.tankBytes&&two.tankBytes==mono.tankBytes&&fr::MultiSourceRoom::feedbackTankCount()==1,"source count leaves tank allocation constant",double(mono.tankBytes));
    const double decay=(energy(mono.lateL,size_t(fs*1.8))+energy(mono.lateR,size_t(fs*1.8)))/(energy(mono.lateL,size_t(fs*.2),size_t(fs*.6))+energy(mono.lateR,size_t(fs*.2),size_t(fs*.6)));
    check(decay<1.e-7,"silent tail decays",decay);
    std::printf("MEMORY fs=%d four_source_prepare_bytes=%zu tank_bytes=%zu\n",fs,mono.totalBytes,mono.tankBytes);
}
}
int main(){std::setvbuf(stdout,nullptr,_IOLBF,0);for(int fs:{44100,48000,96000}){scalarReference(fs);sceneTests(fs);}std::printf("failures=%d\n",failures);return failures?1:0;}
