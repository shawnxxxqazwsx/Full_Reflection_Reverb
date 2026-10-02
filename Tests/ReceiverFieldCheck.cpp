#include "ReceiverField.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <new>
#include <thread>
#include <vector>

namespace {
thread_local bool trackHeap = false;
thread_local std::size_t allocations = 0, deallocations = 0;
constexpr double pi = 3.141592653589793238462643383279502884;
int failures = 0;
void check (bool ok, const char* label)
{
    if (! ok) { ++failures; std::printf ("FAIL %s\n", label); }
}
}

#if defined(__GNUC__) || defined(__clang__)
 #define RECEIVER_TEST_NOINLINE __attribute__((noinline))
#else
 #define RECEIVER_TEST_NOINLINE
#endif
RECEIVER_TEST_NOINLINE void* operator new (std::size_t size)
{
    if (trackHeap) ++allocations;
    if (auto* memory = std::malloc (size ? size : 1)) return memory;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t size) { return ::operator new (size); }
RECEIVER_TEST_NOINLINE void operator delete (void* memory) noexcept
{
    if (trackHeap && memory) ++deallocations;
    std::free (memory);
}
void operator delete[] (void* memory) noexcept { ::operator delete (memory); }
void operator delete (void* memory, std::size_t) noexcept { ::operator delete (memory); }
void operator delete[] (void* memory, std::size_t) noexcept { ::operator delete (memory); }

namespace {
// Integral definition keeps the reference independent and works on standard
// libraries that do not provide the optional C++17 special math functions.
double referenceI0 (double x)
{
    double sum = 0;
    for (int i = 0; i < 128; ++i) sum += std::exp (x * std::cos (pi * (i+.5)/128));
    return sum / 128;
}

// Independent, literal preferred02 inverse cosine sum. Deliberately does not
// use the production FFT, Bessel-series helper, or coefficient indexing.
std::vector<double> directDesign (int fs, double q, double beta, bool side)
{
    constexpr int K = 4096;
    const int delay = int (std::ceil (544.0 * fs / 48000.0));
    std::array<double, K + 1> gain {};
    for (int k = 0; k <= K; ++k)
    {
        const double x = pi * fs * 0.175 * double (k) / (343.0 * K);
        const double rho = k == 0 ? 1.0 : std::sin (x) / x
            - beta * ((3.0 / (x*x) - 1.0) * std::sin (x) / x - 3.0 * std::cos (x) / (x*x));
        gain[std::size_t (k)] = std::sqrt (std::max (0.0, side ? 1.0-rho : 1.0+q*q*rho));
    }
    std::vector<double> result (std::size_t (2*delay+1)), window (result.size());
    double sum = 0.0, windowSum = 0.0;
    for (int i = 0; i <= 2*delay; ++i)
    {
        const int n = i-delay;
        const double phase = pi * double (n) / K;
        double value = gain[0] + gain[K] * ((std::abs (n) % 2) ? -1.0 : 1.0);
        // Stable enough for this reference while genuinely independent of FFT.
        for (int k = 1; k < K; ++k) value += 2.0 * gain[std::size_t (k)] * std::cos (phase*k);
        const double z = double (n) / (delay+1);
        window[std::size_t (i)] = referenceI0 (8.0*std::sqrt (1.0-z*z)) / referenceI0 (8.0);
        result[std::size_t (i)] = value * window[std::size_t (i)] / (2*K);
        sum += result[std::size_t (i)];
        windowSum += window[std::size_t (i)];
    }
    for (std::size_t i = 0; i < result.size(); ++i)
        if (side) result[i] -= sum * window[i] / windowSum;
        else result[i] *= std::sqrt (1.0+q*q) / sum;
    return result;
}

std::vector<float> directFir (const std::vector<float>& input, const std::array<double, fr::ReceiverField::kMaxTaps>& kernel, int taps)
{
    std::vector<float> result (input.size());
    for (std::size_t i = 0; i < input.size(); ++i)
    {
        double value = 0.0;
        for (int k = 0; k < taps && std::size_t (k) <= i; ++k)
            value += input[i-std::size_t (k)] * kernel[std::size_t (k)];
        result[i] = float (value);
    }
    return result;
}

double error (const std::vector<float>& a, const std::vector<float>& b)
{
    double result = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) result = std::max (result, std::abs (double (a[i])-b[i]));
    return result;
}

// The old two banks' selected sample-rounded mean, pinned independently.
double oldMeanDelay (int fs)
{
    switch (fs)
    {
        case 44100: return 586.0;
        case 48000: return 639.0;
        case 96000: return 1278.0;
        default: return 2089.5;
    }
}

std::vector<float> earlyReference (const std::vector<float>& input, int fs, float target)
{
    constexpr double c = -0.36*0.42*0.48;
    const int latency = int (std::ceil (544.0*fs/48000.0));
    std::vector<double> written (input.size());
    std::vector<float> result (input.size());
    double amount = 0.0;
    for (std::size_t i = 0; i < input.size(); ++i)
    {
        amount += .012 * (double (target)-amount);
        const double P = (1-amount)*(1-amount)+amount*amount+2*amount*(1-amount)*c;
        const double gain = std::sqrt (P);
        const double g = std::clamp (-((1-amount)+amount*c)/gain, -.999999, .999999);
        const int D = std::clamp (int (std::floor (amount*amount*oldMeanDelay(fs)/P)),1,4094);
        const double y = -g*input[i] + (i >= std::size_t (D) ? written[i-std::size_t (D)] : 0.0);
        written[i] = input[i]+g*y;
        if (i+std::size_t (latency)<input.size()) result[i+std::size_t (latency)] = float (float(y)*gain);
    }
    return result;
}

void staticChecks (int fs)
{
    constexpr double q = .672*1.2;
    // Distinct nonzero field shapes additionally expose sign/axis regressions.
    const double beta = fs == 44100 ? -1.0 : (fs == 48000 ? 0.0 : 2.0);
    auto coefficients = std::make_unique<fr::ReceiverField::Coefficients> (
        fr::ReceiverField::buildCoefficients (fs,.175,343.0,q,beta));
    auto stage = std::make_unique<fr::ReceiverField>();
    check (stage->prepare (fs,*coefficients), "supported static sample rate prepares");
    const int expectedDelay = fs == 44100 ? 500 : (fs == 48000 ? 544 : 1088);
    check (stage->latencySamples()==expectedDelay, "pinned preferred02 group delay");
    for (int basis=0; basis<2; ++basis)
    {
        const auto expected = directDesign (fs,q,beta,basis!=0);
        const auto& kernel = basis ? coefficients->side : coefficients->mid;
        double kernelError=0, dc=0, energy=0, moment=0, expectedEnergy=0;
        for (int k=0;k<coefficients->taps;++k)
        {
            const double v=kernel[std::size_t(k)];
            kernelError=std::max(kernelError,std::abs(v-expected[std::size_t(k)]));
            dc+=v; energy+=v*v; moment+=k*v*v;
            expectedEnergy+=expected[std::size_t(k)]*expected[std::size_t(k)];
        }
        std::printf("fs=%d beta=%.1f basis=%s D=%d energy=%.12f centroid=%.9f coeffError=%.3g\n",
                    fs,beta,basis?"Side":"Mid",expectedDelay,energy,moment/energy,kernelError);
        check(kernelError<3e-12,"FFT-designed coefficients match independent 4096-bin inverse cosine reference");
        check(std::abs(dc-(basis?0.0:std::sqrt(1+q*q)))<3e-13,"Mid DC normalized and Side DC removed");
        check(std::abs(energy-expectedEnergy)<2e-12,"static FIR energy matches independent preferred02 reference");
        check(std::abs(moment/energy-expectedDelay)<1e-8,"both FIR energy centroids equal declared delay");

        const int count=coefficients->taps+777;
        std::vector<float> left(std::size_t(count),0.f),right(std::size_t(count),0.f);
        left[0]=1;right[0]=basis?-1.f:1.f;
        stage->reset();
        trackHeap=true;stage->processLate(left.data(),right.data(),count);trackHeap=false;
        double sampleError=0,wrongBasis=0;
        for(int i=0;i<count;++i)
        {
            const double m=.5*(double(left[std::size_t(i)])+right[std::size_t(i)]);
            const double s=.5*(double(left[std::size_t(i)])-right[std::size_t(i)]);
            sampleError=std::max(sampleError,std::abs((basis?s:m)-(i<coefficients->taps?kernel[std::size_t(i)]:0.0)));
            wrongBasis=std::max(wrongBasis,std::abs(basis?m:s));
        }
        check(sampleError<6e-8,"partitioned impulse reproduces preferred02 taps without block latency");
        check(wrongBasis==0,"receiver cannot convert pure Mid to Side or Side to Mid");
        const auto wholeLeft=left,wholeRight=right;
        std::fill(left.begin(),left.end(),0);std::fill(right.begin(),right.end(),0);
        left[0]=1;right[0]=basis?-1.f:1.f;stage->reset();
        trackHeap=true;
        for(int i=0,b=0;i<count;++b)
        {
            constexpr int sizes[]{1,3,127,128,129,7,509};
            const int n=std::min(sizes[b%7],count-i);
            stage->processLate(left.data()+i,right.data()+i,n);i+=n;
        }
        trackHeap=false;
        check(left==wholeLeft&&right==wholeRight,"static processing is bit-exact across host block partitions");
    }

    std::vector<float> input(18000),left,right;
    unsigned rng=0x9876u;
    for(auto& x:input){rng=rng*1664525u+1013904223u;x=(float(rng>>8)/8388608.f-1)*.2f;}
    for(float amount:{0.f,.42f,.57f,.92f})
    {
        left=input;right=input;
        const auto expected=earlyReference(input,fs,amount);
        stage->reset();trackHeap=true;
        stage->processEarly(left.data(),right.data(),int(input.size()),amount);
        trackHeap=false;
        const double e=error(left,expected);
        std::printf("fs=%d ER amount=%.2f referenceError=%.3g\n",fs,amount,e);
        check(e==0,"ER sample smoothing, allpass, two float roundings and shared delay reproduce preferred02 exactly");
        check(left==right,"ER identical input retains exact interchannel coherence");
    }
    left.assign(2000,0);right=left;left[0]=right[0]=1;stage->reset();
    stage->processEarly(left.data(),right.data(),int(left.size()),0);
    check(std::all_of(left.begin(),left.begin()+expectedDelay,[](float v){return v==0;})&&left[std::size_t(expectedDelay)]!=0,
          "ER zero-blur response receives exactly the declared common delay");
}

void identityChecks()
{
    check(fr::ReceiverField::betaFromAngularMoment(1.0/3.0)==0,"isotropic angular moment has beta zero");
    check(fr::ReceiverField::betaFromAngularMoment(0)==-1&&fr::ReceiverField::betaFromAngularMoment(1)==2,
          "angular quadrupole uses physical beta limits");
    for(double frequency:{0.,.0001,10.,100.,1000.,10000.})
    {
        const double x=2*pi*frequency*.175/343;
        const double expected=x==0?1:std::sin(x)/x;
        check(std::abs(fr::ReceiverField::coherence(frequency,.175,343,0)-expected)<1e-13,"beta zero is the diffuse sinc field");
        check(fr::ReceiverField::coherence(frequency,0,343,2)==1,"coincident receivers have unit coherence at every frequency");
    }
    auto zeroQ=std::make_unique<fr::ReceiverField::Coefficients>(fr::ReceiverField::buildCoefficients(48000,.175,343,0,1.3));
    auto coincident=std::make_unique<fr::ReceiverField::Coefficients>(fr::ReceiverField::buildCoefficients(48000,0,343,.8064,-1));
    double zeroError=0,coincidentError=0,sidePeak=0;
    for(int i=0;i<zeroQ->taps;++i)
    {
        zeroError=std::max(zeroError,std::abs(zeroQ->mid[std::size_t(i)]-(i==544?1.0:0.0)));
        coincidentError=std::max(coincidentError,std::abs(coincident->mid[std::size_t(i)]-(i==544?std::sqrt(1+.8064*.8064):0.0)));
        sidePeak=std::max(sidePeak,std::abs(coincident->side[std::size_t(i)]));
    }
    check(zeroError<2e-13,"q zero Mid FIR is an exact delayed identity");
    check(coincidentError<2e-13&&sidePeak==0,"coincident receiver geometry is scaled Mid identity with zero Side");
    check(!fr::ReceiverField::buildCoefficients(192001).valid,"rates above 192 kHz fail explicitly");
    check(!fr::ReceiverField::buildCoefficients(std::numeric_limits<double>::quiet_NaN()).valid,"nonfinite rate fails explicitly");
}

void transitionChecks()
{
    constexpr int fs=48000,count=14000,changeAt=3133;
    auto before=std::make_unique<fr::ReceiverField::Coefficients>(fr::ReceiverField::buildCoefficients(fs,.175,343,.4,-1));
    auto after=std::make_unique<fr::ReceiverField::Coefficients>(fr::ReceiverField::buildCoefficients(fs,.175,343,1.05,2));
    before->geometryGeneration=10;after->geometryGeneration=11;
    std::vector<float> input(count),left,right;
    unsigned rng=3;
    for(auto& x:input){rng=rng*1664525u+1013904223u;x=(float(rng>>8)/8388608.f-1)*.5f;}
    const auto oldOutput=directFir(input,before->mid,before->taps);
    const auto newOutput=directFir(input,after->mid,after->taps);
    auto stage=std::make_unique<fr::ReceiverField>();
    stage->prepare(fs,*before);
    stage->setMaximumGeometryGeneration(10);
    left=input;right=input;
    stage->processLate(left.data(),right.data(),changeAt);
    check(stage->publish(*after),"control publishes immutable future geometry target");
    constexpr int releaseAt=5000;
    trackHeap=true;stage->processLate(left.data()+changeAt,right.data()+changeAt,releaseAt-changeAt);trackHeap=false;
    check(stage->audioGeometryGeneration()==10&&!stage->audioTransitioning(),"future geometry cannot advance receiver before room adoption");
    stage->setMaximumGeometryGeneration(11);
    trackHeap=true;stage->processLate(left.data()+releaseAt,right.data()+releaseAt,count-releaseAt);trackHeap=false;
    const int fadeStart=((releaseAt+127)/128)*128;
    constexpr int fadeLength=960;
    double maxError=0;
    for(int i=0;i<count;++i)
    {
        const double x=std::clamp(double(i-fadeStart)/double(fadeLength-1),0.0,1.0);
        const double w=x*x*(3-2*x);
        const double expected=oldOutput[std::size_t(i)]+w*(newOutput[std::size_t(i)]-oldOutput[std::size_t(i)]);
        maxError=std::max(maxError,std::abs(left[std::size_t(i)]-expected));
    }
    std::printf("transition history/reference error=%.3g start=%d length=%d\n",maxError,fadeStart,fadeLength);
    check(maxError<8e-8,"dynamic output is bounded smoothstep between complete-history FIR outputs");
    check(stage->audioGeometryGeneration()==11&&!stage->audioTransitioning(),"geometry transition finishes within bounded fade duration");
    check(left==right,"dynamic receiver preserves centred image");

    const auto oldSide=directFir(input,before->side,before->taps);
    const auto newSide=directFir(input,after->side,after->taps);
    stage->prepare(fs,*before);left=input;right=input;
    for(auto& x:right)x=-x;
    stage->processLate(left.data(),right.data(),changeAt);
    check(stage->publish(*after),"publish Side transition target");
    trackHeap=true;
    for(int i=changeAt,b=0;i<count;++b)
    {
        constexpr int sizes[]{1,137,19,511,64};
        const int n=std::min(sizes[b%5],count-i);
        stage->processLate(left.data()+i,right.data()+i,n);i+=n;
    }
    trackHeap=false;
    maxError=0;double midLeak=0;
    for(int i=0;i<count;++i)
    {
        const int start=((changeAt+127)/128)*128;
        const double x=std::clamp(double(i-start)/double(fadeLength-1),0.0,1.0);
        const double w=x*x*(3-2*x);
        const double expected=oldSide[std::size_t(i)]+w*(newSide[std::size_t(i)]-oldSide[std::size_t(i)]);
        maxError=std::max(maxError,std::abs(left[std::size_t(i)]-expected));
        midLeak=std::max(midLeak,std::abs(double(left[std::size_t(i)])+right[std::size_t(i)]));
    }
    check(maxError<8e-8&&midLeak==0,"Side transitions preserve complete history and basis across irregular host blocks");

    // Coalesce while waiting; adopting scene 11 must not accidentally activate
    // a newer scene 12 or lose its target.
    stage->prepare(fs,*before);stage->setMaximumGeometryGeneration(10);
    check(stage->publish(*after),"publish first waiting scene");
    std::array<float,128> zeros{};
    stage->processLate(zeros.data(),zeros.data(),128);
    after->geometryGeneration=12;
    check(stage->publish(*after),"replace waiting target with newer scene");
    stage->processLate(zeros.data(),zeros.data(),128);
    stage->setMaximumGeometryGeneration(11);
    stage->processLate(zeros.data(),zeros.data(),128);
    check(stage->audioGeometryGeneration()==10,"latest future target waits across intermediate room epoch");
    stage->setMaximumGeometryGeneration(12);
    stage->processLate(zeros.data(),zeros.data(),128);
    check(stage->audioGeometryGeneration()==12,"latest waiting target activates at its room epoch");
    trackHeap=true;stage->reset();stage->processLate(nullptr,zeros.data(),128);stage->processEarly(zeros.data(),nullptr,128,.5f);trackHeap=false;
    check(!stage->audioTransitioning(),"reset commits current eligible target without heap activity");
    auto wrongRate=std::make_unique<fr::ReceiverField::Coefficients>(fr::ReceiverField::buildCoefficients(96000));
    check(!stage->publish(*wrongRate),"publication rejects sample-rate/latency mismatch");
}

void concurrentPublicationCheck()
{
    auto a=std::make_unique<fr::ReceiverField::Coefficients>(fr::ReceiverField::buildCoefficients(48000,.175,343,.5,-1));
    auto b=std::make_unique<fr::ReceiverField::Coefficients>(fr::ReceiverField::buildCoefficients(48000,.175,343,1.05,2));
    auto stage=std::make_unique<fr::ReceiverField>();stage->prepare(48000,*a);
    std::atomic<bool> start{false},done{false};std::atomic<int> rejects{0};
    std::thread worker([&]{while(!start.load(std::memory_order_acquire))std::this_thread::yield();
        for(std::uint64_t i=1;i<=1000;++i){auto& c=(i&1)?*a:*b;c.geometryGeneration=i;if(!stage->publish(c))++rejects;}
        done.store(true,std::memory_order_release);});
    std::array<float,137> left{},right{};
    unsigned rng=9;bool finite=true;int blocks=0;
    start.store(true,std::memory_order_release);trackHeap=true;
    while(!done.load(std::memory_order_acquire)||blocks<150)
    {
        for(int i=0;i<137;++i){rng=rng*1664525u+1013904223u;left[std::size_t(i)]=(float(rng>>8)/8388608.f-1)*.1f;right[std::size_t(i)]=left[std::size_t(i)];}
        stage->processLate(left.data(),right.data(),137);
        for(int i=0;i<137;++i)finite=finite&&std::isfinite(left[std::size_t(i)])&&left[std::size_t(i)]==right[std::size_t(i)];
        ++blocks;
    }
    for(int i=0;i<24;++i)stage->processLate(left.data(),right.data(),137);
    trackHeap=false;worker.join();
    check(rejects==0,"four slots accept concurrent single-producer publication without blocking");
    check(finite,"concurrent targets retain finite coherent output");
    check(stage->audioGeometryGeneration()==1000&&!stage->audioTransitioning(),"latest concurrently published target eventually commits");
    std::printf("concurrent publishes=1000 rejected=%d audioBlocks=%d\n",rejects.load(),blocks);
}

void maximumRateCheck()
{
    auto coefficients=std::make_unique<fr::ReceiverField::Coefficients>(fr::ReceiverField::buildCoefficients(192000,.175,343,.8064,2));
    auto stage=std::make_unique<fr::ReceiverField>();
    check(stage->prepare(192000,*coefficients)&&stage->latencySamples()==2176,"192 kHz bound has enough FIR, history and ER delay capacity");
    std::vector<float> left(192000),right(left.size());left[0]=right[0]=1;
    const auto start=std::chrono::steady_clock::now();
    trackHeap=true;stage->processLate(left.data(),right.data(),int(left.size()));trackHeap=false;
    const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    double maxError=0;
    for(std::size_t i=0;i<left.size();++i)
        maxError=std::max(maxError,std::abs(double(left[i])-(i<std::size_t(coefficients->taps)?coefficients->mid[i]:0.0)));
    check(maxError<6e-8,"192 kHz maximum-size partition history reproduces FIR");
    std::printf("192 kHz one audio second wallTime=%.4f seconds maxError=%.3g objectBytes=%zu\n",seconds,maxError,sizeof(fr::ReceiverField));
}
} // namespace

int main()
{
    identityChecks();
    for(int fs:{44100,48000,96000})staticChecks(fs);
    transitionChecks();
    concurrentPublicationCheck();
    maximumRateCheck();
    check(allocations==0&&deallocations==0,"audio process/reset perform no heap allocation or deallocation");
    std::printf("ReceiverFieldCheck failures=%d audio allocations=%zu deallocations=%zu\n",failures,allocations,deallocations);
    return failures?1:0;
}
