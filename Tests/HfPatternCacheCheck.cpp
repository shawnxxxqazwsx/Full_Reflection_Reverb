// Run the same executable source against uncached/cached ImageSourceEngine,
// then compare stdout's bit hashes. Timings are diagnostic, not pass thresholds.
#include "ImageSourceEngine.h"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <vector>

namespace {
struct Clock { static auto now() { return std::chrono::duration<double> (double (std::clock()) / CLOCKS_PER_SEC); } };
using Samples = std::vector<float>;
fr::IsmBuildResult makeBank (int tag, int count, float fs)
{
    fr::IsmBuildResult b; b.count=count;
    for(int i=0;i<count;++i){auto& t=b.taps[(size_t)i];const float d=17.f+float((i*179+tag*53)%1200)+.137f;
        fr::packLagrange3(d,t.delayIntL,t.hL);fr::packLagrange3(d+.319f,t.delayIntR,t.hR);
        t.gainL=(.4f+float((i*17)%37)/100.f)/float(count);t.gainR=t.gainL*.93f;
        t.diffGainL=t.gainL*.21f;t.diffGainR=t.gainR*.31f;t.lateGainL=t.gainL*.12f;t.lateGainR=t.gainR*.17f;
        const auto air=fr::airFilterFromDistance(1.f+float((i*37+tag)%79),fs,.0012f);
        t.airPoleL=t.airPoleR=air.pole;t.airShelfL=t.airShelfR=air.shelf;
        t.order=i%6;t.delaySeconds=d/fs;
        for(int c=0;c<4;++c){t.spkIndex[c]=(uint8_t)c;t.spkGain[c]=t.gainL*(.25f+.03f*c);}
    }return b;
}
Samples render(float fs,int block,bool speakers,bool swaps)
{
    constexpr int n=4096, streams=10;
    auto e=std::make_unique<fr::ImageSourceEngine>();e->prepare(fs,.25f);
    const auto a=makeBank(1,67,fs),b=makeBank(2,191,fs),c=makeBank(3,127,fs);
    e->publish(a);Samples in(n),out(n*streams);uint32_t seed=123;
    for(int i=0;i<n;++i){seed=1664525u*seed+1013904223u;in[(size_t)i]=(float(seed>>8)/16777216.f-.5f)*.2f;}
    constexpr std::array<int,4> boundaries{{512,640,769,4096}};int event=0;
    for(int at=0;at<n;){
        if(swaps && at==boundaries[(size_t)event]){e->publish(event==0?b:(event==1?c:a));++event;}
        int count=std::min(block,n-at);if(swaps)count=std::min(count,boundaries[(size_t)event]-at);
        float* p[streams];for(int k=0;k<streams;++k)p[k]=out.data()+n*k+at;
        if(speakers)e->processSpeakers(in.data()+at,p,4,p[8],p[9],count,nullptr,p+4);
        else e->process(in.data()+at,p[0],p[1],p[2],p[3],p[4],p[5],count,p[6],p[7]);
        at+=count;
    }return out;
}
uint64_t hash(const Samples& samples){uint64_t h=1469598103934665603ULL;for(float f:samples){uint32_t v;std::memcpy(&v,&f,4);h^=v;h*=1099511628211ULL;}return h;}
void bench(int taps,int block,bool speakers)
{
    const auto bank=makeBank(1,taps,48000);auto e=std::make_unique<fr::ImageSourceEngine>();
    auto t=Clock::now();for(int k=0;k<20;++k)e->prepare(48000,.25f);
    const double prepare=std::chrono::duration<double,std::micro>(Clock::now()-t).count()/20;
    t=Clock::now();for(int k=0;k<500;++k)e->publish(bank);
    const double publish=std::chrono::duration<double,std::micro>(Clock::now()-t).count()/500;
    std::array<float,256> in{},l{},r{},ll{},lr{};float* out[]={l.data(),r.data()};float* spec[]={ll.data(),lr.data()};
    for(int i=0;i<256;++i)in[(size_t)i]=.1f*std::sin(.123f*i);
    t=Clock::now();constexpr int renders=400;
    for(int k=0;k<renders;++k){if(speakers)e->processSpeakers(in.data(),out,2,nullptr,nullptr,block,nullptr,spec);else e->process(in.data(),l.data(),r.data(),nullptr,nullptr,nullptr,nullptr,block,ll.data(),lr.data());}
    const double render=std::chrono::duration<double,std::micro>(Clock::now()-t).count()/renders;
    std::fprintf(stderr,"taps%d block%d %s prepare_us%.3f publish_us%.3f render_us%.3f\n",taps,block,speakers?"speakers":"stereo",prepare,publish,render);
}
}
int main(int argc,char** argv)
{
    if(argc>1 && std::strcmp(argv[1],"--overhead")==0)
    {
        for(int taps:{67,512,2048})for(bool spk:{false,true})bench(taps,0,spk);
        return 0;
    }
    std::FILE* dump=argc>1 ? std::fopen(argv[1],"wb") : nullptr;
    if(argc>1 && !dump)return 2;
    int failures=0;
    for(float fs:{44100.f,48000.f,96000.f})for(bool spk:{false,true})
    {
        const auto x=render(fs,64,spk,false),y=render(fs,257,spk,false);
        const auto s64=render(fs,64,spk,true),s257=render(fs,257,spk,true);
        if(x!=y){++failures;std::fprintf(stderr,"FAIL static partition invariance\n");}
        if(dump)for(const auto* v:{&x,&y,&s64,&s257})
            if(std::fwrite(v->data(),sizeof(float),v->size(),dump)!=v->size())++failures;
        std::printf("fs%.0f speakers%d static64 %016llx static257 %016llx swap64 %016llx swap257 %016llx\n",fs,spk,
            (unsigned long long)hash(x),(unsigned long long)hash(y),(unsigned long long)hash(s64),(unsigned long long)hash(s257));
    }
    if(dump){if(std::fclose(dump)!=0)++failures;return failures?1:0;}
    for(int taps:{67,512,2048})for(int block:{16,64})for(bool spk:{false,true})bench(taps,block,spk);
    return failures?1:0;
}
