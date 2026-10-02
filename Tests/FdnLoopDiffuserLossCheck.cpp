// Every sample spent in a feedback diffuser must incur the same propagation
// loss as the main tank delays. Tests the exponential-similarity invariant,
// not a fitted output T30 or a listening judgement.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>
#define private public
#include "FdnReverb.h"
#undef private

namespace {
int failures = 0;
void check(bool ok, const char* message) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", message);
    failures += !ok;
}
void flatImpulse() {
    for (float fs : {22050.f, 44100.f, 48000.f, 96000.f, 192000.f})
        for (float t60 : {.15f, .35f, 3.2f, 8.f, 14.f}) {
            fr::FdnReverb f; f.prepare(fs);
            fr::FdnConfig c; c.sampleRate=fs; c.rt60=std::min(t60,12.f);
            c.t60LoRatio=c.t60HiRatio=t60/c.rt60; c.hfDamping=0;
            f.setConfig(c);
            double worst=0;
            for (int line=6;line<16;++line) {
                const int d=f.apD_[line]; const double g=f.apG_[line];
                for (int n=0;n<=24*d;++n) {
                    const double y=f.diffuseLong(line,n==0?1.f:0.f);
                    double expected=0;
                    if (n==0) expected=-g;
                    else if (n%d==0) {
                        const int k=n/d;
                        expected=(1-g*g)*std::pow(g,k-1)*std::exp(-std::log(1000.)*n/(fs*t60));
                    }
                    worst=std::max(worst,std::abs(y-expected));
                }
            }
            std::printf("flat diffuser fs%.0f T60%.3f max error %.9g\n",fs,t60,worst);
            check(worst<4.e-7,"AP paths obey exact exponential loss including repeated internal traversals");
        }
}

void flatNetwork() {
    // Strip only the independent 8 Hz blocker and injection/output shaping.
    // A fully distributed flat loss must equal a lossless network multiplied
    // by exp(-alpha*n), for EVERY impulse path and every output line.
    for (float fs : {44100.f,48000.f,96000.f}) for (float t60 : {.35f,3.2f,14.f}) {
        fr::FdnReverb loss,unit; loss.prepare(fs); unit.prepare(fs);
        fr::FdnConfig c; c.sampleRate=fs; c.rt60=std::min(t60,12.f);
        c.t60LoRatio=c.t60HiRatio=t60/c.rt60; c.hfDamping=0; c.modulation=0;
        loss.setConfig(c);unit.setConfig(c);
#ifndef FRR_LOOP_LOSS_BASELINE
        for (int i=6;i<16;++i) unit.apT60Shelf_[i]={};
#endif
        double error=0,reference=0;
        for (int n=0;n<int(fs*.8f);++n) {
            float a[16],b[16];
            const double envelope=std::exp(-std::log(1000.)*n/(fs*t60));
            for (int i=0;i<16;++i) {
                a[i]=loss.diffuseLong(i,loss.gain_[i]*loss.readLine(i,false,1.f/fs));
                b[i]=unit.diffuseLong(i,unit.readLine(i,false,1.f/fs));
                const double expected=double(b[i])*envelope;
                error+=std::pow(double(a[i])-expected,2);reference+=expected*expected;
            }
            for(int step=1;step<16;step*=2) for(int base=0;base<16;base+=2*step)
                for(int j=0;j<step;++j) {
                    const float a0=a[base+j],a1=a[base+j+step],b0=b[base+j],b1=b[base+j+step];
                    a[base+j]=a0+a1;a[base+j+step]=a0-a1;
                    b[base+j]=b0+b1;b[base+j+step]=b0-b1;
                }
            for (int i=0;i<16;++i) {
                const float input=n==0&&i==3?1.f:0.f;
                loss.writeDelay(i,input+.25f*a[i]);unit.writeDelay(i,input+.25f*b[i]);
            }
        }
        const double relative=std::sqrt(error/std::max(reference,1.e-30));
        std::printf("network fs%.0f T60%.3f relative waveform error %.9g\n",fs,t60,relative);
        check(relative<4.e-6,"entire flat feedback network has a uniform exponential envelope");
    }
}

using Complex=std::complex<double>;
Complex shelfResponse(const fr::FdnShelfCoeffs& c,Complex zi) {
    return (double(c.b0)+double(c.b1)*zi)/(1.+double(c.a1)*zi);
}
fr::FdnConfig shapedConfig(float fs,int scenario) {
    fr::FdnConfig c;c.sampleRate=fs;c.rt60=3.2f;c.modulation=0;
    if(scenario==0){c.hfDamping=.28f;c.t60LoRatio=1.2f;c.t60HiRatio=.8f;}
    if(scenario==1){c.hfDamping=.8f;c.roomMean=18;c.ceilingColor=.1f;c.materialT60LoRatio=.7f;c.materialT60HiRatio=.6f;}
    if(scenario==2){c.hfDamping=0;c.t60LoRatio=.4f;c.t60HiRatio=1.8f;}
    if(scenario==3){c.rt60=.15f;c.t60LoRatio=.25f;c.t60HiRatio=.25f;c.hfDamping=1;}
    if(scenario==4){c.rt60=12;c.t60LoRatio=2.25f;c.t60HiRatio=2.25f;c.hfDamping=0;}
    return c;
}
void shelfTransfer() {
    for(float fs:{44100.f,48000.f,96000.f}) for(int scenario=0;scenario<5;++scenario) {
        fr::FdnReverb f;f.prepare(fs);const auto c=shapedConfig(fs,scenario);f.setConfig(c);
        float tLo,tFull;fr::lateT60Bands(c.rt60,c.t60LoRatio*c.materialT60LoRatio,
            c.t60HiRatio*c.materialT60HiRatio,c.hfDamping,c.roomMean,c.ceilingColor,tLo,tFull);
        const float tHi=fr::lateT60KnobBand(c.rt60,c.t60HiRatio*c.materialT60HiRatio);
        double worst=0;bool passive=true,mainUnchanged=true;
        const std::array<double,5> frequencies={0.,300.,4000.,12000.,fs*.5};
        for(int line=6;line<16;++line) {
            const int d=f.apD_[line];const double g=f.apG_[line];
            const auto gain=[&](float t){return float(std::exp(-std::log(1000.)*d/(fs*t)));};
            const auto lo=fr::fdnLowShelf(gain(tLo),gain(tHi),fr::kFdnBandSplitHz,fs);
            const auto hf=fr::fdnLowShelf(1.f,std::min(1.f,gain(tFull)/gain(tHi)),fr::kFdnBandSplitHz,fs);
            std::array<Complex,5> observed{},phase{},rotation{};
            for(int k=0;k<5;++k){phase[k]=1.;rotation[k]=std::polar(1.,-2.*3.141592653589793*frequencies[k]/fs);}
            for(int n=0;n<int(.20f*fs);++n) {
                const double y=f.diffuseLong(line,n==0?1.f:0.f);
                for(int k=0;k<5;++k){observed[k]+=y*phase[k];phase[k]*=rotation[k];}
            }
            for(int k=0;k<5;++k) {
                const Complex delayed=shelfResponse(lo,rotation[k])*shelfResponse(hf,rotation[k])*std::pow(rotation[k],d);
                const Complex expected=(delayed-g)/(1.-g*delayed);
                worst=std::max(worst,std::abs(observed[k]-expected));
                passive=passive&&std::abs(observed[k])<=1.+2.e-6;
            }
            mainUnchanged=mainUnchanged&&f.gainTarget_[line]==fr::fdnLoopGain(f.delayTarget_[line],tLo,fs)
                &&f.gainHiTarget_[line]==fr::fdnLoopGain(f.delayTarget_[line],tHi,fs);
        }
        std::printf("shaped diffuser fs%.0f scenario%d transfer error %.9g\n",fs,scenario,worst);
        check(worst<8.e-6,"running AP transfer matches the two production shelf models for its own delay");
        check(passive,"shaped AP remains passive across DC, low, crossover, high and Nyquist");
        check(mainUnchanged,"main-delay attenuation targets remain unchanged");
    }
}

std::vector<float> render(float fs,int partition,bool resetAfterWarmup) {
    fr::FdnReverb f;f.prepare(fs);auto c=shapedConfig(fs,0);c.modulation=.3f;
    c.predelaySeconds=0;c.handoffSeconds=0;c.velvet=0;f.setConfig(c);
    const int count=int(fs*.5f);std::vector<float> input(count),left(count),right(count),out(2*count);
    unsigned rng=87;for(int n=0;n<int(fs*.04f);++n){rng=rng*1664525u+1013904223u;input[n]=.03f*(float(rng>>8)/8388608.f-1.f);}
    if(resetAfterWarmup){f.process(input.data(),left.data(),right.data(),count);f.reset();}
    for(int n=0;n<count;) {
        // Absolute sample event positions make block partitioning comparable.
        const int event=count/2;
        if(n==event){c=shapedConfig(fs,1);c.modulation=.3f;c.predelaySeconds=0;c.handoffSeconds=0;c.velvet=0;f.setConfig(c);}
        const int stop=n<event?event:count;
        const int size=std::min(partition,stop-n);
        f.process(input.data()+n,left.data()+n,right.data()+n,size);n+=size;
    }
    std::copy(left.begin(),left.end(),out.begin());std::copy(right.begin(),right.end(),out.begin()+count);return out;
}
void stateAndPartition() {
    for(float fs:{44100.f,48000.f,96000.f}) {
        const auto a=render(fs,64,false),b=render(fs,257,false),c=render(fs,64,true);
        double blockError=0,resetError=0;bool finite=true;
        for(size_t n=0;n<a.size();++n){blockError=std::max(blockError,double(std::abs(a[n]-b[n])));resetError=std::max(resetError,double(std::abs(a[n]-c[n])));finite=finite&&std::isfinite(a[n]);}
        std::printf("state fs%.0f partition %.9g reset %.9g\n",fs,blockError,resetError);
        check(blockError<1.e-7,"absolute-time shelf automation is block-partition independent");
        check(resetError<1.e-7,"reset clears the added filter histories and reproduces a fresh tank");
        check(finite,"shaped modulation/automation output is finite");
#ifndef FRR_LOOP_LOSS_BASELINE
        fr::FdnReverb f;f.prepare(fs);auto old=shapedConfig(fs,0);f.setConfig(old);f.heardAudio_=true;
        const auto before=f.apT60Shelf_;const auto priorGain=f.apGain_;
        const auto changed=shapedConfig(fs,1);f.setConfig(changed);
        bool noJump=true,correctStep=true;
        for(int i=6;i<16;++i)noJump=noJump&&before[i].b0==f.apT60Shelf_[i].b0&&before[i].b1==f.apT60Shelf_[i].b1&&before[i].a1==f.apT60Shelf_[i].a1;
        f.tickSmoothers();
        for(int i=6;i<16;++i)correctStep=correctStep&&f.apGain_[i]==priorGain[i]+f.gainSmoothCoeff_*(f.apGainTarget_[i]-priorGain[i]);
        check(noJump,"configuration changes do not jump AP shelf coefficients");
        check(correctStep,"AP attenuation follows the existing continuous 20 ms gain ramp");
#endif
    }
}

void geometryStateControl() {
    fr::FdnReverb queued,control;queued.prepare(48000);control.prepare(48000);
    fr::FdnConfig c;c.rt60=2.5f;c.hfDamping=.35f;c.predelaySeconds=0;c.handoffSeconds=0;c.handoffGain=.5f;c.roomMean=4.333f;
    queued.setConfig(c);control.setConfig(c);queued.applyRoomScale(c);control.applyRoomScale(c);
    constexpr int n=8192;std::vector<float>x(n),a(n),b(n),cL(n),cR(n);x[0]=1;
    queued.process(x.data(),a.data(),b.data(),n);control.process(x.data(),cL.data(),cR.data(),n);x[0]=0;
    queued.process(x.data(),a.data(),b.data(),n);control.process(x.data(),cL.data(),cR.data(),n);
    double before=0;for(int j=0;j<n;++j)before+=double(a[j])*a[j]+double(b[j])*b[j];
    queued.applyRoomScale(c);
    queued.process(x.data(),a.data(),b.data(),n);control.process(x.data(),cL.data(),cR.data(),n);
    double error=0,after=0;for(int j=0;j<n;++j){error=std::max(error,double(std::max(std::abs(a[j]-cL[j]),std::abs(b[j]-cR[j]))));after+=double(a[j])*a[j]+double(b[j])*b[j];}
    std::printf("geometry same-room publication/control max error %.9g natural adjacent-window ratio %.9g\n",error,after/before);
    check(error==0&&after>1.e-8,"same-room geometry publication matches a no-publication control sample-for-sample");
}

void automationSettles() {
#ifndef FRR_LOOP_LOSS_BASELINE
    for(float fs:{44100.f,48000.f,96000.f,192000.f}) {
        fr::FdnReverb f;f.prepare(fs);auto shortDark=shapedConfig(fs,3),longFlat=shapedConfig(fs,4);
        f.setConfig(shortDark);f.heardAudio_=true;
        for(int direction=0;direction<2;++direction) {
            f.setConfig(direction==0?longFlat:shortDark);
            for(int n=0;n<int(fs);++n)f.tickSmoothers();
            bool targets=true,coefficients=true,hfIdentity=true;
            double worst=0;
            for(int i=6;i<16;++i) {
                worst=std::max(worst,std::abs(f.apGain_[i]-double(f.apGainTarget_[i])));
                targets=targets&&float(f.apGain_[i])==f.apGainTarget_[i]&&float(f.apGainHi_[i])==f.apGainHiTarget_[i]&&float(f.apGainHf_[i])==f.apGainHfTarget_[i];
                const auto expected=fr::fdnLowShelf(f.apGainTarget_[i],f.apGainHiTarget_[i],fr::kFdnBandSplitHz,fs);
                const auto actual=f.apT60Shelf_[i];
                coefficients=coefficients&&expected.b0==actual.b0&&expected.b1==actual.b1&&expected.a1==actual.a1;
                if(direction==0)hfIdentity=hfIdentity&&f.apHfShelf_[i].b0==1.f&&f.apHfShelf_[i].b1==0.f&&f.apHfShelf_[i].a1==0.f;
            }
            std::printf("settling fs%.0f direction%d max gain error %.9g\n",fs,direction,worst);
            check(targets&&coefficients,"AP automation converges to the requested steady-state coefficients");
            check(hfIdentity,"turning HF damping off reaches exact unity");
        }
    }
#endif
}
}
int main() { flatImpulse();flatNetwork();shelfTransfer();stateAndPartition();geometryStateControl();automationSettles();std::printf("FDN diffuser loss: %d failure(s)\n",failures); return failures?1:0; }
