// Regression tests for the 2026-09 algorithm audit. No JUCE or playback.
#include <algorithm>
#include <array>
#include <atomic>
#include <vector>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <complex>
#include <thread>
#include <string>
#define private public
#include "FdnReverb.h"
#undef private
#include "SpeakerLayout.h"

namespace {
int failures = 0;
void check (bool ok, const char* what) {
    std::printf ("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++failures;
}
void queueStress() {
    fr::FdnReverb f; f.prepare (48000);
    std::atomic<bool> start {false};
    std::thread producer ([&] {
        while (! start.load (std::memory_order_acquire)) {}
        for (int k=0;k<10000;++k) {
            fr::FdnConfig c; c.roomMean = 2.f + (k%20); c.handoffGain = .1f + .01f*(k%10);
            if (k&1) f.queueConfig(c); else f.applyRoomScale(c);
            (void) f.totalDelaySeconds();
        }
    });
    start.store(true,std::memory_order_release);
    float x[64]{},l[64]{},r[64]{};
    bool finite=true;
    for(int k=0;k<12000;++k){
        f.process(x,l,r,64);
        for(float y:l) finite=finite&&std::isfinite(y);
    }
    producer.join();
    check(finite,"geometry queue stress is finite (run with ThreadSanitizer to check races)");
}
void velvetAndState() {
    for(float fs:{44100.f,48000.f,96000.f}) {
        fr::FdnReverb f; f.prepare(fs);
        int pos=0,neg=0;float sum=0;
        for(int i=0;i<f.velvetTankN_;++i){float s=f.velvetSign_[i];pos+=s>0;neg+=s<0;sum+=s;}
        std::printf("velvet fs%.0f N%d pos%d neg%d DC%.5f\n",fs,f.velvetTankN_,pos,neg,sum/std::sqrt(float(f.velvetTankN_)));
        check(pos>=f.velvetTankN_/4 && neg>=f.velvetTankN_/4,"velvet has both random polarities");
        check(std::abs(sum)/std::sqrt(float(f.velvetTankN_))<1.5f,"velvet avoids coherent DC boost");
    }
    fr::FdnReverb f;f.prepare(48000);fr::FdnConfig c;c.rt60=3.2f;f.setConfig(c);
    float x[64]{},l[64]{},r[64]{};f.process(x,l,r,64);c.rt60=5.5f;f.setConfig(c);f.process(x,l,r,64);
    const int before=f.delayFadeLeft_;c.hfDamping=.5f;f.setConfig(c);
    check(before>0 && f.delayFadeLeft_==before,"unrelated parameter retains active retune fade");
    fr::FdnConfig oldc;c.t60LoRatio=1.5f;c.t60HiRatio=.5f;
    f.queueConfig(oldc);f.setConfig(c);f.process(x,l,r,64);
    check(f.config().t60LoRatio==1.5f&&f.config().t60HiRatio==.5f,"stale geometry cannot overwrite new T60 knobs");
#ifndef FRR_AUDIT_BASELINE
    oldc.materialT60LoRatio=.8f;oldc.materialT60HiRatio=.7f;
    f.queueConfig(oldc);f.process(x,l,r,64);
    check(f.config().materialT60LoRatio==.8f&&f.config().materialT60HiRatio==.7f,"geometry updates material factors separately");
#endif
    fr::FdnConfig room;room.roomMean=16;f.applyRoomScale(room);room.handoffGain=.34f;f.queueConfig(room);f.process(x,l,r,64);
    int expected[16];f.computeDelayLengths(room,expected);bool equal=true;for(int i=0;i<16;i++)equal=equal&&f.length_[i]==expected[i];
    check(equal,"metadata publication preserves pending room lengths");
    f.queueConfig(room);f.prepare(96000);f.process(x,l,r,64);
    check(f.config().sampleRate==96000.f,"prepare discards queued configuration from the previous sample rate");
    fr::FdnReverb handoff;handoff.prepare(48000);fr::FdnConfig oldJoin;
    oldJoin.rt60=.35f;oldJoin.handoffSeconds=.065f;
    const float bandEnergy=.03f,fadeSeconds=.026f;
    oldJoin.handoffGain=fr::handoffGainFromEdr(oldJoin.handoffSeconds+.5f*fadeSeconds,bandEnergy,oldJoin.rt60);
#ifndef FRR_AUDIT_BASELINE
    oldJoin.handoffBandEnergy=bandEnergy;oldJoin.handoffFadeSeconds=fadeSeconds;
#endif
    auto newJoin=oldJoin;newJoin.rt60=8.f;
    const float expectedGain=fr::handoffGainFromEdr(newJoin.handoffSeconds+.5f*fadeSeconds,bandEnergy,newJoin.rt60);
    newJoin.handoffGain=expectedGain;
    handoff.queueConfig(oldJoin);handoff.setConfig(newJoin);handoff.process(x,l,r,64);
    check(std::abs(handoff.config().handoffGain-expectedGain)<1.e-6f,"queued geometry derives handoff gain from current RT60 and actual fade");
}
std::complex<double> stationaryRead(float fs,float d,float freq) {
    fr::FdnReverb f;f.prepare(fs);f.modDepthNow_=0;
    std::complex<double> ph{};const int n=24000;
    for(int j=0;j<n;++j){
        const double w=fr::kTwoPi*double(freq)*j/fs;
        f.lines_[0][f.write_[0]]=float(std::sin(w));
        const float y=f.readDelay(0,d,true,1.f/fs);
        if(j>=n-4800)ph+=double(y)*std::exp(std::complex<double>(0,-w));
        f.write_[0]=(f.write_[0]+1)%f.allocated_[0];
    }
    return ph*(2./4800.);
}
void interpolation() {
    for(float fs:{44100.f,48000.f,96000.f}) {
        const float freq=fs/3;
        const auto a=stationaryRead(fs,2203.f-.001f,freq),b=stationaryRead(fs,2203.f+.001f,freq);
        const double deg=std::arg(b/a)*180/3.141592653589793;
        std::printf("Thiran fs%.0f wrap phase %.6f degrees gains %.6f %.6f\n",fs,deg,std::abs(a),std::abs(b));
        check(std::abs(deg)<2.,"integer-anchor crossing has no HF phase step");
        check(std::abs(std::abs(a)-1.)<.01&&std::abs(std::abs(b)-1.)<.01,"stationary Thiran remains unit magnitude");
    }
}
void retuneSourceContinuity() {
    for(float fs:{44100.f,48000.f,96000.f}) {
        fr::FdnReverb a,b;a.prepare(fs);b.prepare(fs);
        a.modDepthNow_=b.modDepthNow_=1.f;
        for(int n=0;n<12000;++n){
            const float x=std::sin(fr::kTwoPi*(fs/3)*n/fs);
            a.writeDelay(0,x);b.writeDelay(0,x);
            a.readLine(0,true,1.f/fs);b.readLine(0,true,1.f/fs);
        }
        a.heardAudio_=true;fr::FdnConfig changed;changed.rt60=8;changed.modulation=1;
        a.setConfig(changed); // Exercises state capture through the actual retune entry point.
        const float x=std::sin(fr::kTwoPi*(fs/3)*12000/fs);
        a.writeDelay(0,x);b.writeDelay(0,x);
        const float ya=a.readLine(0,true,1.f/fs),yb=b.readLine(0,true,1.f/fs);
        std::printf("modulated retune fs%.0f first-sample delta %.9g\n",fs,ya-yb);
        check(std::abs(ya-yb)<1.e-6f,"retune begins at the unchanged modulated old branch");
        check(a.modSin_[0]==b.modSin_[0]&&a.modCos_[0]==b.modCos_[0],"two retune taps share exactly one LFO advance");
    }
}
void movingRead() {
    for(float fs:{44100.f,48000.f,96000.f}) for(int line:{0,15}) {
        fr::FdnReverb f;f.prepare(fs);f.modDepthNow_=1;
        const double freq=std::min(20000.,.45*fs);double peak=0,tail=0;
        const int n=int(fs*7);
        for(int j=0;j<n;j++){
            const float in=j<int(fs*5)?float(std::sin(fr::kTwoPi*freq*j/fs)):0.f;
            f.lines_[line][f.write_[line]]=in;
            const float y=f.readDelay(line,2203,true,1.f/fs);
            peak=std::max(peak,double(std::abs(y)));
            if(j>=int(fs*6))tail+=double(y)*y;
            f.write_[line]=(f.write_[line]+1)%f.allocated_[line];
        }
        std::printf("moving Thiran fs%.0f line%d peak%.7f silent tail%.3e\n",fs,line,peak,tail/fs);
        check(std::isfinite(peak)&&peak<1.10&&tail/fs<1.e-10,"slow integer crossings keep allpass state bounded and clear on silence");
    }
}
void stability(float fs,int block,int variation) {
    fr::FdnReverb f;f.prepare(fs);fr::FdnConfig c;c.rt60=8;c.t60LoRatio=c.t60HiRatio=1.5f;
    c.hfDamping=0;c.modulation=0;c.velvet=1;c.handoffSeconds=.05f;c.predelaySeconds=0;c.roomMean=4.333f;f.setConfig(c);
    const int n=int(fs*12);std::vector<float>x(block),l(block),r(block);double first=0,last=0,peak=0;bool finite=true;
    int done=0,b=0;
    while(done<n) {
        const int count=std::min(block,n-done);std::fill(x.begin(),x.end(),0);if(done==0)x[0]=.01f;
        if(done>=fs) {
            c.rt60=(b&1)?8.f:7.99f;
            if(variation==1){c.modulation=(b&1)?1.f:0.f;c.hfDamping=(b%3)*.4f;}
            if(variation==2){c.rt60=(b&1)?8.f:.35f;c.roomMean=(b&1)?12.f:2.f;c.modulation=.3f;f.applyRoomScale(c);}
            f.setConfig(c);
        }
        f.process(x.data(),l.data(),r.data(),count);
        for(int i=0;i<count;i++){
            const double e=double(l[i])*l[i]+double(r[i])*r[i];finite=finite&&std::isfinite(e);peak=std::max(peak,double(std::max(std::abs(l[i]),std::abs(r[i]))));
            if(done+i>=fs&&done+i<2*fs)first+=e;
            if(done+i>=10*fs)last+=e;
        }
        done+=count;++b;
    }
    const double ratio=last/(2*std::max(first,1.e-30));
    std::printf("automation fs%.0f block%d mode%d peak %.8g late/early %.8g\n",fs,block,variation,peak,ratio);
    check(finite&&peak<.02&&ratio<.1,"silent tail remains bounded and decays during automation");
}
std::vector<float> bedRender(const std::vector<float>& in,float width) {
    fr::FdnReverb f;f.prepare(48000);fr::FdnConfig c;c.rt60=3.2f;c.hfDamping=0;c.modulation=0;c.lateWidth=width;f.setConfig(c);
    float weights[256];fr::fillFdnDecode916(weights);
#ifdef FRR_AUDIT_BASELINE
    f.setSurroundDecode(weights,16);
#else
    f.setSurroundDecode(weights,16,3);
#endif
    const int n=int(in.size());std::vector<float> out(16*n);float*ptr[16];for(int c=0;c<16;c++)ptr[c]=out.data()+c*n;
    f.processSurround(in.data(),ptr,16,n);return out;
}
void widthLinear() {
    constexpr int n=12000;std::vector<float>a(n),b(n),sum(n);uint32_t rng=123;
    for(int i=0;i<1500;i++){rng=rng*1664525u+1013904223u;a[i]=float(int(rng>>16)-32768)/32768*.01f; rng=rng*1664525u+1013904223u;b[i]=float(int(rng>>16)-32768)/32768*.008f;sum[i]=a[i]+b[i];}
    auto ya=bedRender(a,1.6f),yb=bedRender(b,1.6f),ys=bedRender(sum,1.6f),unity=bedRender(sum,1.f);
    double err=0,ref=0,lfe=0;
    for(int i=0;i<int(ys.size());i++){err+=std::pow(double(ys[i]-ya[i]-yb[i]),2);ref+=double(ys[i])*ys[i];}
    for(int i=0;i<n;i++)lfe=std::max(lfe,double(std::abs(ys[3*n+i]-unity[3*n+i])));
    std::printf("bed width relative superposition error %.8g LFE delta %.8g\n",std::sqrt(err/std::max(ref,1.e-30)),lfe);
    check(err/std::max(ref,1.e-30)<1.e-10,"speaker-bed width is linear across signal zero crossings");
    check(lfe<1.e-7,"speaker-bed width preserves the designated LFE");
    fr::FdnReverb fallback;fallback.prepare(48000);fr::FdnConfig c;c.lateWidth=1.6f;fallback.setConfig(c);
    std::vector<float> scratch(4*n);float* outs[4];for(int ch=0;ch<4;ch++)outs[ch]=scratch.data()+ch*n;
    fallback.processSurround(sum.data(),outs,4,n);
    double unused=0;for(int i=2*n;i<4*n;i++)unused+=std::abs(scratch[i]);
    check(unused==0,"missing-decoder fallback leaves unassigned output rows silent");
}
}
int main(int argc,char**argv) {
    if(argc>1&&std::string(argv[1])=="--queue-only"){queueStress();return failures?1:0;}
    velvetAndState();interpolation();retuneSourceContinuity();movingRead();widthLinear();
    for(float fs:{44100.f,48000.f,96000.f}){
        stability(fs,int(std::lround(.020*fs)),0);
        stability(fs,64,1);
        stability(fs,256,2);
    }
    queueStress();
    std::printf("FDN audit regression: %d failure(s)\n",failures);return failures?1:0;
}
