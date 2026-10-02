#include "PluginProcessor.h"
#include "Parameters.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

// Actual processor regression. The common stereo wet calibration applies to
// both equal-stereo and true-mono input, so their responses must still match.
// The original mono-summed input fails the anti-tail and input-swap gates.
namespace {
using Audio = std::vector<float>;
int failures = 0;
void expect (bool ok, int sr, const char* name, double value)
{
    std::printf ("%s %d %s %.12g\n", ok ? "PASS" : "FAIL", sr, name, value);
    failures += ok ? 0 : 1;
}
double energy (const Audio& a, size_t start = 0)
{
    double e = 0.0;
    for (size_t i = start; i < a.size(); ++i) e += double(a[i]) * a[i];
    return e;
}
double relative (const Audio& a, const Audio& b)
{
    double e = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        const double d = double(a[i]) - b[i]; e += d * d;
    }
    return std::sqrt (e / std::max (energy (b), 1.e-30));
}
Audio combine (const Audio& a, const Audio& b, float sign)
{
    Audio out (a.size());
    for (size_t i = 0; i < a.size(); ++i) out[i] = a[i] + sign * b[i];
    return out;
}
Audio fold (const Audio& a)
{
    Audio out (a.size() / 2);
    for (size_t i = 0; i < out.size(); ++i) out[i] = a[2*i] + a[2*i+1];
    return out;
}
Audio render (int sr, const Audio& in, bool monoBus = false)
{
    auto p = std::make_unique<FullReflectionReverbProcessor>();
    p->setNonRealtime (true);
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (monoBus ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    if (!p->setBusesLayout (layout)) std::abort();
    auto* q = p->apvts.getParameter (IDs::dryWet);
    q->setValueNotifyingHost (q->convertTo0to1 (1.0f));
    constexpr int blockSize = 256;
    p->prepareToPlay (sr, blockSize);
    juce::AudioBuffer<float> b (2, blockSize);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < sr;) {
        const int n = std::min (blockSize, sr - pos);
        b.setSize (2, n, false, false, true); b.clear();
        p->processBlock (b, midi); pos += n;
    }
    const int total = int(in.size() / 2) + 2 * sr;
    Audio out (size_t(total) * 2);
    for (int pos = 0; pos < total;) {
        const int n = std::min (blockSize, total - pos);
        b.setSize (2, n, false, false, true); b.clear();
        for (int i = 0; i < n && size_t(pos+i)*2 < in.size(); ++i)
            for (int c = 0; c < 2; ++c) b.setSample (c, i, in[size_t(pos+i)*2+c]);
        p->processBlock (b, midi);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c) out[size_t(pos+i)*2+c] = b.getSample (c, i);
        pos += n;
    }
    p->releaseResources();
    return out;
}
}
int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    for (const int sr : { 44100, 48000, 96000 }) {
        const int frames = sr;
        Audio mono (size_t(frames)*2), anti (mono.size()), dual (mono.size()),
              swapped (mono.size()), mid (mono.size()), side (mono.size());
        for (int i = 0; i < frames; ++i) {
            const double t = double(i) / sr;
            const float a = float(.025 * (std::sin(2*3.141592653589793*397*t)
                                           + std::sin(2*3.141592653589793*2081*t)));
            const float b = float(.025 * (std::sin(2*3.141592653589793*503*t)
                                           + std::sin(2*3.141592653589793*2377*t)));
            const float m = .5f * (a+b), s = .5f * (a-b);
            const size_t j = size_t(i)*2;
            mono[j]=mono[j+1]=a; anti[j]=a; anti[j+1]=-a;
            dual[j]=a; dual[j+1]=b; swapped[j]=b; swapped[j+1]=a;
            mid[j]=mid[j+1]=m; side[j]=s; side[j+1]=-s;
        }
        const auto m = render(sr,mono), mb = render(sr,mono,true),
                   a = render(sr,anti), d = render(sr,dual),
                   w = render(sr,swapped), cm = render(sr,mid), s = render(sr,side);
        bool finite = true;
        for (const auto* x : { &m,&mb,&a,&d,&w,&cm,&s })
            for (float v : *x) finite = finite && std::isfinite(v);
        expect(finite,sr,"all outputs finite",0);
        const double monoError = relative(m,mb);
        expect(monoError < 3.e-7,sr,"equal stereo and true mono share calibrated response",monoError);
        const double antiRatio = std::sqrt(energy(a)/std::max(energy(m),1.e-30));
        expect(antiRatio > .01,sr,"antiphase retains wet response",antiRatio);
        const size_t tailStart = size_t(1.15*sr)*2;
        const double tailRatio = std::sqrt(energy(a,tailStart)/std::max(energy(m,tailStart),1.e-30));
        expect(tailRatio > .01 && energy(a,tailStart) > 1.e-10,sr,"antiphase excites late tail",tailRatio);
        const double swapChange = relative(w,d);
        expect(swapChange > .001,sr,"swapping independent input changes output",swapChange);
        const auto inc = combine(d,cm,-1), swappedInc = combine(w,cm,-1);
        const auto swapSum = combine(inc,swappedInc,1);
        const double oddError = std::sqrt(energy(swapSum)/std::max(energy(inc),1.e-30));
        expect(oddError < 3.e-4,sr,"swapping reverses incremental Side",oddError);
        const double sideError = relative(inc,s);
        expect(sideError < 3.e-4,sr,"increment equals independently rendered Side",sideError);
        const double antiFold = std::sqrt(energy(fold(a))/std::max(energy(a),1.e-30));
        const double sideFold = std::sqrt(energy(fold(s))/std::max(energy(s),1.e-30));
        const double foldError = relative(fold(d),fold(cm));
        expect(std::max({antiFold,sideFold,foldError}) < 3.e-4,sr,"added Side contributes zero mono fold",std::max({antiFold,sideFold,foldError}));
    }
    return failures ? 1 : 0;
}
