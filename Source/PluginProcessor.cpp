#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "RoomSizePresets.h"

namespace
{
    constexpr const char* kGeometryIds[] = {
        IDs::roomWidth, IDs::roomDepth, IDs::roomHeight,
        IDs::srcX, IDs::srcY, IDs::srcZ,
        IDs::lisX, IDs::lisY, IDs::lisZ,
        IDs::ismOrder, IDs::wallBeta, IDs::randomizeIsm,
        IDs::wallBetaL, IDs::wallBetaR, IDs::wallBetaF, IDs::wallBetaB,
        IDs::wallBetaFloor, IDs::wallBetaCeil, IDs::airAbsorption
    };

    constexpr const char* kLateIds[] = {
        IDs::rt60, IDs::hfDamping, IDs::preDelay
    };

    bool isInList (const juce::String& id, const char* const* list, int n)
    {
        for (int i = 0; i < n; ++i)
            if (id == list[i])
                return true;
        return false;
    }
}

FullReflectionReverbProcessor::FullReflectionReverbProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            apvts.addParameterListener (ranged->getParameterID(), this);
}

FullReflectionReverbProcessor::~FullReflectionReverbProcessor()
{
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            apvts.removeParameterListener (ranged->getParameterID(), this);

    cancelPendingUpdate();
}

float FullReflectionReverbProcessor::readParam (const char* id) const
{
    if (auto* p = apvts.getRawParameterValue (id))
        return p->load();
    return 0.0f;
}

fr::IsmConfig FullReflectionReverbProcessor::currentIsmConfig() const
{
    fr::IsmConfig c;
    c.lx = readParam (IDs::roomWidth);
    c.ly = readParam (IDs::roomDepth);
    c.lz = readParam (IDs::roomHeight);
    c.src = { readParam (IDs::srcX), readParam (IDs::srcY), readParam (IDs::srcZ) };
    c.lis = { readParam (IDs::lisX), readParam (IDs::lisY), readParam (IDs::lisZ) };
    c.order = juce::roundToInt (readParam (IDs::ismOrder));
    c.beta = readParam (IDs::wallBeta);
    c.perWallExplicit = true;
    constexpr float kDefaultBeta = 0.98f;
    const float global = readParam (IDs::wallBeta);
    auto faceBeta = [this, global] (const char* id) -> float
    {
        return fr::scaledWallBeta (global, readParam (id), kDefaultBeta);
    };
    c.wallBeta[(int) fr::WallFace::Left]    = faceBeta (IDs::wallBetaL);
    c.wallBeta[(int) fr::WallFace::Right]   = faceBeta (IDs::wallBetaR);
    c.wallBeta[(int) fr::WallFace::Front]   = faceBeta (IDs::wallBetaF);
    c.wallBeta[(int) fr::WallFace::Back]    = faceBeta (IDs::wallBetaB);
    c.wallBeta[(int) fr::WallFace::Floor]   = faceBeta (IDs::wallBetaFloor);
    c.wallBeta[(int) fr::WallFace::Ceiling] = faceBeta (IDs::wallBetaCeil);
    c.randomize = readParam (IDs::randomizeIsm) >= 0.5f;
    c.sampleRate = (float) sampleRate_;
    c.includeDirect = false;
    c.earSeparation = 0.175f;
    c.speedOfSound = fr::kSpeedOfSound;
    c.airAbsorption = readParam (IDs::airAbsorption);
    c.rt60 = readParam (IDs::rt60);
    return c;
}

fr::FdnConfig FullReflectionReverbProcessor::currentFdnConfig (float handoffSec, float handoffGain) const
{
    fr::FdnConfig c;
    c.sampleRate = (float) sampleRate_;
    c.rt60 = readParam (IDs::rt60);
    c.hfDamping = readParam (IDs::hfDamping);
    c.predelaySeconds = readParam (IDs::preDelay) * 0.001f;
    c.handoffSeconds = handoffSec;
    c.handoffGain = handoffGain;
    c.roomMean = (readParam (IDs::roomWidth) + readParam (IDs::roomDepth) + readParam (IDs::roomHeight)) / 3.0f;
    return c;
}

void FullReflectionReverbProcessor::applyRoomSizePreset (int index)
{
    fr::applyRoomSizePreset (index, [this] (const char* id, float value)
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
        if (p == nullptr)
            return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    });
}

void FullReflectionReverbProcessor::clampPositionsToRoom()
{
    const float margin = 0.05f;
    const float lx = readParam (IDs::roomWidth);
    const float ly = readParam (IDs::roomDepth);
    const float lz = readParam (IDs::roomHeight);

    auto nudge = [this] (const char* id, float lo, float hi)
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
        if (p == nullptr)
            return;
        const float v = readParam (id);
        const float c = fr::clampf (v, lo, std::max (lo, hi));
        if (std::abs (c - v) <= 1.0e-4f)
            return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (c));
        p->endChangeGesture();
    };

    nudge (IDs::srcX, margin, lx - margin);
    nudge (IDs::srcY, margin, ly - margin);
    nudge (IDs::srcZ, margin, lz - margin);
    nudge (IDs::lisX, margin, lx - margin);
    nudge (IDs::lisY, margin, ly - margin);
    nudge (IDs::lisZ, margin, lz - margin);
}

void FullReflectionReverbProcessor::rebuildEarly() noexcept
{
    clampPositionsToRoom();

    auto built = fr::ImageSourceEngine::buildTaps (currentIsmConfig());
    ism_.publish (built);

    auto fdnCfg = currentFdnConfig (built.lateHandoffSeconds, built.lateHandoffGain);
    fdn_.applyRoomScale (fdnCfg);
}

void FullReflectionReverbProcessor::applyLateConfig() noexcept
{
    const float fade0 = ism_.publishedHandoffSeconds();
    const float tMix = fade0 + 0.009f; // fade is 18 ms, centred on tMix
    const float gain = fr::handoffGainFromEdr (tMix, ism_.publishedHandoffBandEnergy(),
                                              readParam (IDs::rt60));
    auto fdnCfg = currentFdnConfig (fade0, gain);
    fdn_.setConfig (fdnCfg); // no allocation — safe on the audio thread
}

void FullReflectionReverbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sampleRate_ = sampleRate;
    maxBlock_ = juce::jmax (samplesPerBlock, 32);

    ism_.prepare (sampleRate, 1.80f);
    fdn_.prepare (sampleRate);
    rebuildEarly();

    const double ramp = 0.03;
    dryWetSm_.reset (sampleRate, ramp);
    mixSm_.reset (sampleRate, ramp);
    gainSm_.reset (sampleRate, ramp);
    dryWetSm_.setCurrentAndTargetValue (readParam (IDs::dryWet));
    mixSm_.setCurrentAndTargetValue (readParam (IDs::earlyLateMix));
    gainSm_.setCurrentAndTargetValue (fr::dbToGain (readParam (IDs::outputGain)));

    geometryDirty_.store (false);
    lateDirty_.store (false);
}

void FullReflectionReverbProcessor::releaseResources()
{
    ism_.reset();
    fdn_.reset();
}

bool FullReflectionReverbProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::stereo())
        return false;

    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void FullReflectionReverbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    const int nIn = getTotalNumInputChannels();
    const int nOut = getTotalNumOutputChannels();

    for (int ch = nIn; ch < nOut; ++ch)
        buffer.clear (ch, 0, n);

    if (n <= 0)
        return;

    if (readParam (IDs::bypass) >= 0.5f)
        return;

    if (geometryDirty_.exchange (false))
        triggerAsyncUpdate();
    if (lateDirty_.exchange (false))
        applyLateConfig();

    dryWetSm_.setTargetValue (readParam (IDs::dryWet));
    mixSm_.setTargetValue (readParam (IDs::earlyLateMix));
    gainSm_.setTargetValue (fr::dbToGain (readParam (IDs::outputGain)));

    const int chunk = juce::jmin (n, (int) inScratch_.size());
    float* outL = buffer.getWritePointer (0);
    float* outR = nOut > 1 ? buffer.getWritePointer (1) : outL;
    const float* inL = buffer.getReadPointer (0);
    const float* inR = nIn > 1 ? buffer.getReadPointer (1) : inL;

    int done = 0;
    while (done < n)
    {
        const int m = juce::jmin (chunk, n - done);

        for (int i = 0; i < m; ++i)
            inScratch_[(size_t) i] = 0.5f * (inL[done + i] + inR[done + i]);

        ism_.process (inScratch_.data(), earlyL_.data(), earlyR_.data(), m);
        for (int i = 0; i < m; ++i)
            inScratch_[(size_t) i] += 0.16f * 0.5f * (earlyL_[(size_t) i] + earlyR_[(size_t) i]);
        fdn_.process (inScratch_.data(), lateL_.data(), lateR_.data(), m);

        for (int i = 0; i < m; ++i)
        {
            const float dw = dryWetSm_.getNextValue();
            const float mix = mixSm_.getNextValue();
            const float g = gainSm_.getNextValue();
            const float wetL = (1.0f - mix) * earlyL_[(size_t) i] + mix * lateL_[(size_t) i];
            const float wetR = (1.0f - mix) * earlyR_[(size_t) i] + mix * lateR_[(size_t) i];
            outL[done + i] = (inL[done + i] * (1.0f - dw) + wetL * dw) * g;
            outR[done + i] = (inR[done + i] * (1.0f - dw) + wetR * dw) * g;
        }

        done += m;
    }
}

void FullReflectionReverbProcessor::parameterChanged (const juce::String& parameterID, float)
{
    if (isInList (parameterID, kGeometryIds, (int) std::size (kGeometryIds)))
        geometryDirty_.store (true, std::memory_order_release);
    else if (isInList (parameterID, kLateIds, (int) std::size (kLateIds)))
        lateDirty_.store (true, std::memory_order_release);
}

void FullReflectionReverbProcessor::handleAsyncUpdate()
{
    rebuildEarly();
}

double FullReflectionReverbProcessor::getTailLengthSeconds() const
{
    return (double) readParam (IDs::rt60) + 0.25;
}

void FullReflectionReverbProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void FullReflectionReverbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* FullReflectionReverbProcessor::createEditor()
{
    return new FullReflectionReverbEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FullReflectionReverbProcessor();
}
