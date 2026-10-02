#include "PluginProcessor.h"
#include "Parameters.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <new>
#include <thread>
#include <vector>

namespace { thread_local bool watchAlloc=false;thread_local size_t callbackAlloc=0; }
void* operator new(std::size_t n){if(watchAlloc)++callbackAlloc;if(void*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete(void*p)noexcept{std::free(p);}void operator delete[](void*p)noexcept{std::free(p);}
void operator delete(void*p,std::size_t)noexcept{std::free(p);}void operator delete[](void*p,std::size_t)noexcept{std::free(p);}
namespace {
using P=FullReflectionReverbProcessor;using Audio=std::vector<float>;int failures=0;
void expect(bool ok,const char*what,double value=0){std::printf("%s %s %.12g\n",ok?"PASS":"FAIL",what,value);if(!ok)++failures;}
void set(P&p,const char*id,float value){auto*q=p.apvts.getParameter(id);if(q)q->setValueNotifyingHost(q->convertTo0to1(value));}
double energy(const Audio&x,size_t start=0){double e=0;for(size_t i=start;i<x.size();++i)e+=double(x[i])*x[i];return e;}
double relative(const Audio&x,const Audio&y){double e=0;for(size_t i=0;i<x.size();++i){double d=double(x[i])-y[i];e+=d*d;}return std::sqrt(e/std::max(energy(y),1e-30));}
double peak(const Audio&x){double p=0;for(float v:x)p=std::max(p,std::abs(double(v)));return p;}
double threadCpuUs(){
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec t{};if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)==0)return double(t.tv_sec)*1e6+double(t.tv_nsec)*.001;
#endif
    return 0;
}
Audio sum(const Audio&a,const Audio&b,float gain=1){Audio c(a.size());for(size_t i=0;i<c.size();++i)c[i]=a[i]+gain*b[i];return c;}
fr::MultiSourceScene stereo(float gap=1.f){return fr::MultiSourceScene::defaultStereo({3,1,1.6f},gap);}
std::unique_ptr<P> make(int fs,bool mode=true,float dryWet=1.f,float mix=.7f,bool offline=true,const fr::MultiSourceScene&scene=stereo())
{
    auto p=std::make_unique<P>();p->setNonRealtime(offline);
    set(*p,IDs::roomWidth,6);set(*p,IDs::roomDepth,4);set(*p,IDs::roomHeight,3);
    set(*p,IDs::srcX,3);set(*p,IDs::srcY,1);set(*p,IDs::srcZ,1.6f);
    set(*p,IDs::lisX,3);set(*p,IDs::lisY,3);set(*p,IDs::lisZ,1.6f);
    set(*p,IDs::ismOrder,2);set(*p,IDs::randomizeIsm,0);set(*p,IDs::scatter,0);
    set(*p,IDs::rt60,.8f);set(*p,IDs::modulation,.3f);set(*p,IDs::dryWet,dryWet);set(*p,IDs::earlyLateMix,mix);
    set(*p,IDs::outputGain,0);p->setSourceScene(scene,mode);p->prepareToPlay(fs,256);return p;
}
Audio render(P&p,const Audio&input,int blockSize=127,bool count=false)
{
    const int frames=int(input.size()/2);Audio out(input.size());juce::AudioBuffer<float>b(2,blockSize);juce::MidiBuffer midi;
    for(int pos=0;pos<frames;){int n=std::min(blockSize,frames-pos);b.setSize(2,n,false,false,true);
        for(int i=0;i<n;++i){b.setSample(0,i,input[size_t(pos+i)*2]);b.setSample(1,i,input[size_t(pos+i)*2+1]);}
        watchAlloc=count;p.processBlock(b,midi);watchAlloc=false;
        for(int i=0;i<n;++i){out[size_t(pos+i)*2]=b.getSample(0,i);out[size_t(pos+i)*2+1]=b.getSample(1,i);}pos+=n;}
    bool finite=true;for(float x:out)finite=finite&&std::isfinite(x);expect(finite,"actual processor output finite");return out;
}
Audio impulse(int fs,float l,float r,double seconds=1.0){Audio x(size_t(int(fs*seconds))*2,0.f);x[0]=l;x[1]=r;return x;}
Audio silence(int fs,double seconds){return Audio(size_t(int(fs*seconds))*2,0.f);}
bool sameScene(const fr::MultiSourceScene&a,const fr::MultiSourceScene&b)
{
    for(size_t i=0;i<a.sources.size();++i){const auto&x=a.sources[i];const auto&y=b.sources[i];
        if(x.id!=y.id||x.enabled!=y.enabled||x.position.x!=y.position.x||x.position.y!=y.position.y||x.position.z!=y.position.z||x.gain!=y.gain||x.routeL!=y.routeL||x.routeR!=y.routeR)return false;}return true;
}
void stateTests()
{
    auto p=make(48000);const auto initial=p->sourceScene();
    expect(initial.sources[2].id==0&&initial.sources[3].id==0,"unused disabled source slots preserve zero IDs");
    auto scene=stereo();scene.sources[0].id=11;scene.sources[1].id=19;
    scene.sources[0].gain=.27f;scene.sources[0].routeL=.75f;scene.sources[0].routeR=-.25f;
    scene.sources[1].position={4.1f,1.3f,2.1f};scene.sources[2]={31,true,{2.2f,2.1f,.8f},.41f,.2f,.8f};p->setSourceScene(scene,true);
    juce::MemoryBlock saved;p->getStateInformation(saved);auto restored=std::make_unique<P>();restored->setStateInformation(saved.getData(),int(saved.getSize()));
    expect(restored->sourceSceneEnabled()&&sameScene(p->sourceScene(),restored->sourceScene()),"source routing/position/gain/ID/enabled serialize and restore");
    auto legacy=p->apvts.copyState();auto node=legacy.getChildWithName("SourceScene");if(node.isValid())legacy.removeChild(node,nullptr);
    juce::MemoryBlock old;if(auto xml=legacy.createXml())juce::AudioProcessor::copyXmlToBinary(*xml,old);
    restored->setStateInformation(old.getData(),int(old.getSize()));expect(!restored->sourceSceneEnabled(),"old state without SourceScene selects legacy path");
    restored->prepareToPlay(48000,256);expect(restored->getLatencySamples()==0,"old state reports original zero latency");
    auto oldReference=make(48000,false);oldReference->setStateInformation(old.getData(),int(old.getSize()));oldReference->prepareToPlay(48000,256);
    const auto input=impulse(48000,.02f,.01f,.3);const auto a=render(*restored,input),b=render(*oldReference,input);
    expect(relative(a,b)==0,"loading old state after new state preserves legacy output exactly");
    p->releaseResources();restored->releaseResources();oldReference->releaseResources();
}
void angularPrior()
{
    fr::IsmConfig geometry;geometry.lis={3,3,1.6f};geometry.src={3,1,1.6f};geometry.scatter=.6f;geometry.order=3;
    auto scene=stereo();scene.sources[0].gain=.3f;scene.sources[1].gain=.7f;
    const auto built=fr::MultiSourceRoom::buildScene(geometry,scene);
    double energy=0,moment=0,specOnly=0;
    for(const auto&s:built->source)if(s.definition.id&&s.definition.enabled)
        for(int i=0;i<s.taps.count;++i){const auto&t=s.taps.taps[size_t(i)];const double g2=double(s.definition.gain)*s.definition.gain*(double(s.definition.routeL)*s.definition.routeL+double(s.definition.routeR)*s.definition.routeR);
            const double e=.5*g2*(double(t.gainL)*t.gainL+double(t.gainR)*t.gainR+double(t.diffGainL)*t.diffGainL+double(t.diffGainR)*t.diffGainR+double(t.lateGainL)*t.lateGainL+double(t.lateGainR)*t.lateGainR);
            energy+=e;moment+=e*double(t.dirX)*t.dirX;specOnly+=.5*g2*(double(t.gainL)*t.gainL+double(t.gainR)*t.gainR);}
    expect(energy>specOnly*1.001,"angular prior fixture exercises diffuse and last-order energy",energy/std::max(specOnly,1e-30));
    expect(std::abs(energy-built->totalReflectedWeight)<1e-12&&std::abs(moment-built->weightedDirX2)<1e-12,"receiver prior includes all reflected branches with source gain squared");
    auto zeroRoute=scene;zeroRoute.sources[2]={31,true,{5,2,1.6f},2.f,0.f,0.f};
    const auto silent=fr::MultiSourceRoom::buildScene(geometry,zeroRoute);
    expect(silent->totalReflectedWeight==built->totalReflectedWeight&&silent->weightedDirX2==built->weightedDirX2&&silent->activeSources==built->activeSources,
        "enabled zero-route source changes neither receiver prior nor active routed count");
    auto equivalent=scene;for(auto&s:equivalent.sources){s.gain*=2.f;s.routeL*=.5f;s.routeR*=.5f;}
    const auto scaled=fr::MultiSourceRoom::buildScene(geometry,equivalent);
    expect(scaled->totalReflectedWeight==built->totalReflectedWeight&&scaled->weightedDirX2==built->weightedDirX2,
        "moving scale between source gain and routing preserves receiver prior");
}
void dryTests(int fs)
{
    auto p=make(fs,true,0);Audio in(size_t(fs/8)*2);for(size_t i=0;i<in.size()/2;++i){in[2*i]=float(.03*std::sin(.37*double(i)));in[2*i+1]=float(.02*std::cos(.19*double(i)));}
    const auto out=render(*p,in);const int delay=p->sourceSceneLatencySamples();Audio expected(in.size(),0.f);
    for(size_t i=size_t(delay)*2;i<expected.size();++i)expected[i]=in[i-size_t(delay)*2];
    expect(p->getLatencySamples()==delay&&delay>0,"new mode reports receiver latency",delay);
    expect(relative(out,expected)==0,"new mode dryWet zero is exact stereo dry delayed by reported latency",relative(out,expected));p->releaseResources();
    auto bypass=make(fs,true,1);set(*bypass,IDs::bypass,1);bypass->prepareToPlay(fs,256);const auto bp=render(*bypass,in);
    expect(relative(bp,expected)==0,"new mode bypass preserves exact aligned dry",relative(bp,expected));bypass->releaseResources();
}
void signalTests(int fs)
{
    const auto both=impulse(fs,.04f,.027f),left=impulse(fs,.04f,0),right=impulse(fs,0,.027f),anti=impulse(fs,.04f,-.04f),equal=impulse(fs,.04f,.04f);
    auto p=make(fs);const auto combined=render(*p,both);p->releaseResources();
    p=make(fs);const auto l=render(*p,left);p->releaseResources();p=make(fs);const auto r=render(*p,right);p->releaseResources();
    expect(energy(l)>1e-12&&energy(r)>1e-12&&relative(l,r)>.01,"L-only and R-only each excite distinct actual responses");
    const auto independentSum=sum(l,r);
    const double superpositionError=relative(independentSum,combined);
    const double superpositionGainDb=10*std::log10(energy(independentSum)/std::max(energy(combined),1e-30));
    // Match the established ProcessorAudit tolerance for the existing float
    // 25 Hz wet high-pass. Raw shared-tank superposition has its tighter gate
    // in MultiSourceRoomRegression; final float IIR states amplify rounding.
    expect(superpositionError<1e-3&&std::abs(superpositionGainDb)<.01,
        "unequal L/R superposition meets existing float-IIR precision contract",superpositionError);
    std::printf("SUPERPOSITION_GAIN_ERROR_DB %.12g\n",superpositionGainDb);
    p=make(fs);const auto antiphase=render(*p,anti);p->releaseResources();
    const double tail=energy(antiphase,size_t(fs*.2)*2);expect(tail>1e-10,"separated antiphase retains actual late tail",tail);
    Audio scalarFold(anti.size(),0.f);p=make(fs);const auto cancelledBaseline=render(*p,scalarFold);p->releaseResources();
    expect(energy(cancelledBaseline)==0&&tail>1e-10,"new input path passes where scalar-fold baseline cancels");
    p=make(fs,true,1,.7f,true,stereo(0));const auto coincidentAnti=render(*p,anti);p->releaseResources();
    expect(energy(coincidentAnti)<1e-24,"coincident antiphase cancels through actual receiver/output path",energy(coincidentAnti));
    auto perm=stereo();std::swap(perm.sources[0],perm.sources[1]);p=make(fs,true,1,.7f,true,perm);const auto reordered=render(*p,both,193);p->releaseResources();
    expect(relative(reordered,combined)==0,"source permutation and alternate callback size leave actual output identical",relative(reordered,combined));
    auto silentSource=stereo();silentSource.sources[2]={31,true,{5,2,1.6f},2.f,0.f,0.f};
    p=make(fs,true,1,.7f,true,silentSource);const auto silentAdded=render(*p,both);p->releaseResources();
    expect(relative(silentAdded,combined)==0,"enabled zero-route source leaves existing actual output unchanged",relative(silentAdded,combined));
    p=make(fs,true,1,.7f,true,stereo(0));const auto co=render(*p,equal);p->releaseResources();auto single=stereo(0);single.sources[0].gain=1;single.sources[1].enabled=false;
    p=make(fs,true,1,.7f,true,single);const auto one=render(*p,equal);p->releaseResources();
    expect(relative(co,one)<5e-5,"coincident half-gain pair matches actual single-source mono reference",relative(co,one));
}
void injectEdit()
{
    constexpr int fs=48000;auto changed=make(fs,true,1,1),target=make(fs,true,1,1),untouched=make(fs,true,1,1);
    for(auto*p:{changed.get(),target.get(),untouched.get()})render(*p,silence(fs,.1));
    set(*changed,IDs::fdnInject,0);set(*target,IDs::fdnInject,0);
    // Force the reference late-config refresh without advancing its clock or
    // changing the final RT60. An omitted Inject notification fails this gate.
    set(*target,IDs::rt60,.81f);set(*target,IDs::rt60,.8f);
    for(auto*p:{changed.get(),target.get(),untouched.get()})render(*p,silence(fs,.4));
    const auto in=impulse(fs,.04f,.03f,.8),a=render(*changed,in),b=render(*target,in),u=render(*untouched,in);
    expect(relative(u,b)>1e-5,"Inject fixture distinguishes unchanged send from zero send",relative(u,b));
    expect(relative(a,b)==0,"live Inject edit reaches new-mode DSP without touching another knob",relative(a,b));
    changed->releaseResources();target->releaseResources();untouched->releaseResources();
}
void realtimeEdits(int blockSize)
{
    constexpr int fs=48000;auto p=make(fs,true,1,.7f,false);juce::AudioBuffer<float>b(2,blockSize);juce::MidiBuffer midi;
    auto scene=p->sourceScene();callbackAlloc=0;double maxAfterReset=0;bool finite=true,epochs=true;uint32_t previous=p->sourceAudioMetadata().generation;
    double maxRegularUs=0,maxSourceCommitUs=0,maxModeCommitUs=0,maxRegularCpuUs=0,maxSourceCpuUs=0,maxModeCpuUs=0;
    std::array<double,1024> regularWall{},regularCpu{};int regularCount=0,modeCommits=0,sourceCommits=0;
    std::array<double,1024> pairedCpu{},legacyCpu{};int pairedCount=0,legacyCount=0;
    double toPairedCpu=0,toLegacyCpu=0;
    double maxResetWallUs=0,maxResetCpuUs=0;int resetCallbacks=0;
    double maxResumeWallUs=0,maxResumeCpuUs=0;int resumeCallbacks=0;bool commitMuted=true,resetSilent=true;
    std::array<double,9> resetStepCpu{};
    auto tick=[&](bool impulse=false){
        b.clear();if(impulse){b.setSample(0,0,.05f);b.setSample(1,0,.03f);}
        const bool oldMode=p->sourceModeActive();const auto oldEpoch=p->sourceAudioMetadata().generation;
        const bool wasReset=p->sourceModeResetInProgress();
        const auto start=std::chrono::steady_clock::now();const double cpuStart=threadCpuUs();watchAlloc=true;p->processBlock(b,midi);watchAlloc=false;
        const double elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        const double cpu=threadCpuUs()-cpuStart;
        const bool resetAfter=p->sourceModeResetInProgress();
        const bool modeChanged=oldMode!=p->sourceModeActive();
        const bool resetCallback=resetAfter||modeChanged;
        const bool resumeCallback=wasReset&&!resetAfter&&!modeChanged;
        if(resetCallback){maxResetWallUs=std::max(maxResetWallUs,elapsed);maxResetCpuUs=std::max(maxResetCpuUs,cpu);++resetCallbacks;const int step=std::clamp(p->sourceModeResetStep(),0,8);resetStepCpu[size_t(step)]=std::max(resetStepCpu[size_t(step)],cpu);}
        if(resumeCallback){maxResumeWallUs=std::max(maxResumeWallUs,elapsed);maxResumeCpuUs=std::max(maxResumeCpuUs,cpu);++resumeCallbacks;}
        if(modeChanged)commitMuted=commitMuted&&resetAfter;
        if(oldMode!=p->sourceModeActive()){maxModeCommitUs=std::max(maxModeCommitUs,elapsed);maxModeCpuUs=std::max(maxModeCpuUs,cpu);if(p->sourceModeActive())toPairedCpu=cpu;else toLegacyCpu=cpu;++modeCommits;}
        else if(oldEpoch!=p->sourceAudioMetadata().generation){maxSourceCommitUs=std::max(maxSourceCommitUs,elapsed);maxSourceCpuUs=std::max(maxSourceCpuUs,cpu);++sourceCommits;}
        else if(!resetCallback&&!resumeCallback){maxRegularUs=std::max(maxRegularUs,elapsed);maxRegularCpuUs=std::max(maxRegularCpuUs,cpu);if(regularCount<int(regularWall.size())){regularWall[size_t(regularCount)]=elapsed;regularCpu[size_t(regularCount++)]=cpu;}if(p->sourceModeActive()){if(pairedCount<int(pairedCpu.size()))pairedCpu[size_t(pairedCount++)]=cpu;}else if(legacyCount<int(legacyCpu.size()))legacyCpu[size_t(legacyCount++)]=cpu;}
        for(int c=0;c<2;++c)for(int i=0;i<b.getNumSamples();++i){finite=finite&&std::isfinite(b.getSample(c,i));if(resetCallback)resetSilent=resetSilent&&b.getSample(c,i)==0.f;}
        if(p->sourceModeActive())epochs=epochs&&p->sourceReceiverGeneration()<=p->sourceAudioMetadata().generation;};
    tick(true);for(int i=0;i<40;++i)tick();
    scene.sources[0].position.x=1.5f;scene.sources[1].gain=.3f;p->setSourceScene(scene,true);
    bool applied=false;for(int i=0;i<400&&!applied;++i){tick();applied=p->sourceAudioMetadata().generation>previous;std::this_thread::sleep_for(std::chrono::milliseconds(2));}
    expect(applied,"realtime source edits reach the actual audio scene without message pumping");
    p->setSourceScene(scene,false);
    for(int i=0;i<160;++i){tick();std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    for(int i=0;i<20;++i){tick();for(int c=0;c<2;++c)for(int j=0;j<blockSize;++j)maxAfterReset=std::max(maxAfterReset,std::abs(double(b.getSample(c,j))));}
    expect(!p->sourceModeActive()&&maxAfterReset<1e-15,"switching to legacy discards previous paired tail",maxAfterReset);
    previous=p->sourceAudioMetadata().generation;p->setSourceScene(scene,true);bool enabled=false;
    for(int i=0;i<180;++i){tick();enabled=enabled||p->sourceAudioMetadata().generation>previous;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    maxAfterReset=0;for(int i=0;i<20;++i){tick();for(int c=0;c<2;++c)for(int j=0;j<blockSize;++j)maxAfterReset=std::max(maxAfterReset,std::abs(double(b.getSample(c,j))));}
    expect(enabled&&p->sourceModeActive()&&maxAfterReset<1e-15,"re-enabling paired mode does not resurrect old tails",maxAfterReset);
    expect(epochs&&p->sourceReceiverGeneration()==p->sourceAudioMetadata().generation,
        "actual receiver never runs ahead of room scene and settles to its epoch",double(p->sourceReceiverGeneration()));
    expect(finite,"mode and source transitions remain finite");expect(callbackAlloc==0,"actual realtime mode/source edits allocate nothing in processBlock",double(callbackAlloc));
    expect(modeCommits>=2&&sourceCommits>=1,"timing measurement includes real mode and source commits");
    std::printf("CALLBACK_TIMING fs=%d block=%d deadline_us=%.3f regular_max_us=%.3f source_commit_max_us=%.3f mode_commit_max_us=%.3f source_commits=%d mode_commits=%d\n",
        fs,blockSize,1.e6*blockSize/fs,maxRegularUs,maxSourceCommitUs,maxModeCommitUs,sourceCommits,modeCommits);
    std::sort(regularWall.begin(),regularWall.begin()+regularCount);std::sort(regularCpu.begin(),regularCpu.begin()+regularCount);
    std::printf("CALLBACK_CPU fs=%d block=%d regular_max_us=%.3f source_commit_max_us=%.3f mode_commit_max_us=%.3f regular_median_wall_us=%.3f regular_median_cpu_us=%.3f samples=%d\n",
        fs,blockSize,maxRegularCpuUs,maxSourceCpuUs,maxModeCpuUs,regularWall[size_t(regularCount/2)],regularCpu[size_t(regularCount/2)],regularCount);
    std::sort(pairedCpu.begin(),pairedCpu.begin()+pairedCount);std::sort(legacyCpu.begin(),legacyCpu.begin()+legacyCount);
    std::printf("CALLBACK_CPU_BY_MODE block=%d paired_median_us=%.3f paired_max_us=%.3f legacy_median_us=%.3f legacy_max_us=%.3f commit_to_paired_us=%.3f commit_to_legacy_us=%.3f paired_samples=%d legacy_samples=%d\n",
        blockSize,pairedCpu[size_t(pairedCount/2)],pairedCpu[size_t(std::max(0,pairedCount-1))],legacyCpu[size_t(legacyCount/2)],legacyCpu[size_t(std::max(0,legacyCount-1))],toPairedCpu,toLegacyCpu,pairedCount,legacyCount);
    std::printf("STAGED_RESET_CALLBACK block=%d max_wall_us=%.3f max_cpu_us=%.3f callbacks=%d step1_us=%.3f step2_us=%.3f step3_us=%.3f step4_us=%.3f step5_us=%.3f step6_us=%.3f step7_us=%.3f step8_us=%.3f\n",
        blockSize,maxResetWallUs,maxResetCpuUs,resetCallbacks,resetStepCpu[1],resetStepCpu[2],resetStepCpu[3],resetStepCpu[4],resetStepCpu[5],resetStepCpu[6],resetStepCpu[7],resetStepCpu[8]);
    expect(resetCallbacks>=2,"timing includes bounded reset component callbacks");
    std::printf("STAGED_RESUME_CALLBACK block=%d max_wall_us=%.3f max_cpu_us=%.3f callbacks=%d\n",blockSize,maxResumeWallUs,maxResumeCpuUs,resumeCallbacks);
    expect(commitMuted&&resetSilent,"final reset commit remains exactly muted for its entire callback");
    expect(resumeCallbacks==modeCommits,"DSP resumes on the callback after each muted mode commit",resumeCallbacks);
    p->releaseResources();
}
void interruptedModeReset()
{
    constexpr int fs=48000,blockSize=64;
    auto p=make(fs,true,1,.7f,false);juce::AudioBuffer<float>b(2,blockSize);juce::MidiBuffer midi;
    auto scene=p->sourceScene();bool finite=true,muted=true;callbackAlloc=0;
    auto tick=[&](bool impulse=false){
        b.clear();if(impulse){b.setSample(0,0,.1f);b.setSample(1,0,-.07f);}
        watchAlloc=true;p->processBlock(b,midi);watchAlloc=false;
        for(int c=0;c<2;++c)for(int i=0;i<blockSize;++i){const float value=b.getSample(c,i);finite=finite&&std::isfinite(value);if(p->sourceModeResetInProgress())muted=muted&&value==0.f;}
    };
    tick(true);for(int i=0;i<80;++i)tick();
    p->setSourceScene(scene,false);bool reachedPartial=false;
    for(int i=0;i<400&&!reachedPartial;++i){tick();reachedPartial=p->sourceModeResetInProgress()&&p->sourceModeResetStep()>0&&p->sourceModeResetStep()<8;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    expect(reachedPartial,"toggle fixture reaches a partially cleared shared tank");
    const auto previous=p->sourceAudioMetadata().generation;scene.sources[0].position.x=1.8f;p->setSourceScene(scene,true);
    // Let the control worker publish while the simulated callback is stopped,
    // so this fixture exercises reversal before the old destination commits.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    bool settled=false,committedOldTarget=false;for(int i=0;i<400&&!settled;++i){tick();committedOldTarget=committedOldTarget||!p->sourceModeActive();settled=!p->sourceModeResetInProgress()&&p->sourceModeActive()&&p->sourceAudioMetadata().generation>previous;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    double maxTail=0;for(int i=0;i<100;++i){tick();for(int c=0;c<2;++c)for(int j=0;j<blockSize;++j)maxTail=std::max(maxTail,std::abs(double(b.getSample(c,j))));}
    expect(settled,"reversing a partial mode reset reaches the latest requested mode and scene");
    expect(!committedOldTarget,"reversal fixture completes before the superseded mode commits");
    expect(muted,"partly reset callbacks emit exact silence at wet-only mix");
    expect(maxTail==0,"interrupted reset never resurrects the previous tail",maxTail);
    expect(finite&&callbackAlloc==0,"interrupted reset remains finite and allocation-free",double(callbackAlloc));
    expect(p->sourceReceiverGeneration()==p->sourceAudioMetadata().generation,"interrupted reset retains receiver/scene epoch agreement");
    p->releaseResources();
}
}
int main(int argc,char**argv)
{
    std::setvbuf(stdout,nullptr,_IOLBF,0);juce::ScopedJuceInitialiser_GUI init;
    if(argc>1&&std::strcmp(argv[1],"--timing")==0){realtimeEdits(64);realtimeEdits(256);interruptedModeReset();std::printf("failures=%d\n",failures);return failures?1:0;}
    const bool smoke=argc>1&&std::strcmp(argv[1],"--smoke")==0;
    angularPrior();stateTests();injectEdit();
    if(smoke){dryTests(48000);signalTests(48000);}else for(int fs:{44100,48000,96000}){std::printf("SAMPLE_RATE %d\n",fs);dryTests(fs);signalTests(fs);}
    realtimeEdits(64);realtimeEdits(256);interruptedModeReset();std::printf("failures=%d\n",failures);return failures?1:0;
}
