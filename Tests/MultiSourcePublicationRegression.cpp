#include "MultiSourceRoom.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <thread>

namespace { thread_local bool watch=false;std::atomic<unsigned> allocationCount{0}; }
void* operator new(std::size_t n){if(void*p=std::malloc(n)){if(watch)++allocationCount;return p;}throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void*p)noexcept{std::free(p);}void operator delete[](void*p)noexcept{std::free(p);}
void operator delete(void*p,std::size_t)noexcept{std::free(p);}void operator delete[](void*p,std::size_t)noexcept{std::free(p);}
namespace {
int failures=0;
void check(bool ok,const char*what,double value=0){std::printf("%s %s %.12g\n",ok?"PASS":"FAIL",what,value);if(!ok)++failures;}
double stamp(const fr::IsmBuildResult& b){double s=double(b.count)*1.e6;for(int i=0;i<std::min(b.count,64);++i){const auto&t=b.taps[size_t(i)];s+=double(t.delaySeconds)*1.e3;s+=double(t.gainL)+double(t.gainR);}return s;}
}
int main()
{
    std::setvbuf(stdout,nullptr,_IOLBF,0);
    auto room=std::make_unique<fr::MultiSourceRoom>();room->prepare(48000);
    fr::FdnConfig fdn;fdn.sampleRate=48000;fdn.modulation=.3f;fdn.rt60=.8f;room->setConfig(fdn);
    fr::IsmConfig geometry;geometry.lis={3,3,1.6f};geometry.src={3,1,1.6f};geometry.order=2;geometry.randomize=false;
    auto a=fr::MultiSourceScene::defaultStereo(geometry.src),b=a;
    b.sources[0].position.x=1.5f;b.sources[1].position.x=4.5f;
    auto A=fr::MultiSourceRoom::buildScene(geometry,a),B=fr::MultiSourceRoom::buildScene(geometry,b);
    room->publish(*A,fdn);
    constexpr int block=127;std::array<float,block>L{},R{},el{},er{},ll{},lr{};
    L[0]=.1f;R[0]=-.1f;
    unsigned mismatch=0;bool finite=true;
    auto render=[&]{
        watch=true;
        room->adoptPendingScene();
        const auto generation=room->audioMetadata().generation;
        const auto& expected=(generation&1)?*A:*B;
        for(int i=0;i<2;++i)if(room->debugSourceBankStamp(expected.source[size_t(i)].definition.id)!=stamp(expected.source[size_t(i)].taps))++mismatch;
        room->process(L.data(),R.data(),el.data(),er.data(),ll.data(),lr.data(),block,false);
        watch=false;
        for(int i=0;i<block;++i)finite=finite&&std::isfinite(el[size_t(i)])&&std::isfinite(er[size_t(i)])&&std::isfinite(ll[size_t(i)])&&std::isfinite(lr[size_t(i)]);
        L.fill(0);R.fill(0);
    };
    render();
    std::atomic<bool> finished{false};
    std::thread producer([&]{for(int i=2;i<=121;++i){room->publish((i&1)?*A:*B,fdn);if((i%3)==0)std::this_thread::yield();}finished=true;});
    for(int i=0;i<450;++i)render();
    producer.join();for(int i=0;i<12;++i)render();
    check(finished,"producer completes while audio continues");
    check(mismatch==0,"scene metadata and all ISM banks share every adopted epoch",mismatch);
    check(room->audioMetadata().generation==121,"rapid geometry edits settle to newest scene",room->audioMetadata().generation);
    check(finite,"geometry publication and paired tail remain finite");
    check(allocationCount==0,"publication adoption and audio processing allocate nothing",allocationCount);
    const auto memory=room->allocatedTankBytes();
    auto four=a;four.sources[2]={3,true,{1,1,1.6f},.25f,.5f,.5f};four.sources[3]={4,true,{5,1,1.6f},.25f,.5f,-.5f};
    auto Four=fr::MultiSourceRoom::buildScene(geometry,four);room->publish(*Four,fdn);
    watch=true;for(int i=0;i<12;++i)room->process(L.data(),R.data(),el.data(),er.data(),ll.data(),lr.data(),block);watch=false;
    check(room->audioMetadata().activeSources==4,"adding four sources reaches audio scene");
    auto one=a;one.sources[1]={};auto One=fr::MultiSourceRoom::buildScene(geometry,one);room->publish(*One,fdn);
    watch=true;for(int i=0;i<12;++i)room->process(L.data(),R.data(),el.data(),er.data(),ll.data(),lr.data(),block);watch=false;
    check(room->audioMetadata().activeSources==1,"removing sources reaches audio scene");
    check(memory==room->allocatedTankBytes(),"add/remove does not allocate another tank");
    check(allocationCount==0,"source identity adoption also allocates nothing",allocationCount);
    std::printf("failures=%d\n",failures);return failures?1:0;
}
