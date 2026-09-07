#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FanWrapPresets.h"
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
    c.immersive = (getTotalNumOutputChannels() >= 16)
                      ? fr::ImmersiveLayout::atmos916
                      : fr::ImmersiveLayout::stereo;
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

void FullReflectionReverbProcessor::setFloatParam (const char* id, float value)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
    if (p == nullptr)
        return;
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (value));
    p->endChangeGesture();
}

void FullReflectionReverbProcessor::setChoiceIndex (const char* id, int index)
{
    auto* p = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id));
    if (p == nullptr)
        return;
    p->beginChangeGesture();
    *p = index;
    p->endChangeGesture();
}

void FullReflectionReverbProcessor::applyRoomSizePreset (int index)
{
    fr::applyRoomSizePreset (index, [this] (const char* id, float value)
    {
        setFloatParam (id, value);
    });

    if (index < 0 || index >= fr::kNumRoomSizePresets)
        return;

    setChoiceIndex (IDs::planShape, (int) fr::shapeForRoomSizeKey (fr::kRoomSizePresets[index].key));
    setChoiceIndex (IDs::ceilingType, (int) fr::CeilingType::flat);
}

void FullReflectionReverbProcessor::applyFanWrapPreset (int index)
{
    fr::applyFanWrapPreset (index, [this] (const char* id, float value)
    {
        setFloatParam (id, value);
    });

    if (index < 0 || index >= fr::kNumFanWrapPresets)
        return;

    const auto& p = fr::kFanWrapPresets[index];
    setChoiceIndex (IDs::planShape, (int) p.shape);
    setChoiceIndex (IDs::ceilingType, (int) p.ceiling);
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
    applyImmersiveRouting();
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

namespace
{
    int channelIndexOf (const juce::AudioChannelSet& set, juce::AudioChannelSet::ChannelType t)
    {
        for (int i = 0; i < set.size(); ++i)
            if (set.getTypeOfChannel (i) == t)
                return i;
        return -1;
    }

    void fillHostMap (const juce::AudioChannelSet& set, std::array<int, fr::kMaxSpeakers>& host)
    {
        using CT = juce::AudioChannelSet::ChannelType;
        host.fill (-1);
        auto assign = [&] (fr::SpkRole role, CT t)
        {
            const int r = (int) role;
            if (host[(size_t) r] < 0)
                host[(size_t) r] = channelIndexOf (set, t);
        };

        assign (fr::SpkRole::L,   CT::left);
        assign (fr::SpkRole::R,   CT::right);
        assign (fr::SpkRole::C,   CT::centre);
        assign (fr::SpkRole::LFE, CT::LFE);
        assign (fr::SpkRole::Lss, CT::leftSurroundSide);
        assign (fr::SpkRole::Rss, CT::rightSurroundSide);
        assign (fr::SpkRole::Lsr, CT::leftSurroundRear);
        assign (fr::SpkRole::Rsr, CT::rightSurroundRear);
        assign (fr::SpkRole::Lw,  CT::wideLeft);
        assign (fr::SpkRole::Rw,  CT::wideRight);
        assign (fr::SpkRole::Tfl, CT::topFrontLeft);
        assign (fr::SpkRole::Tfr, CT::topFrontRight);
        assign (fr::SpkRole::Tsl, CT::topSideLeft);
        assign (fr::SpkRole::Tsr, CT::topSideRight);
        assign (fr::SpkRole::Trl, CT::topRearLeft);
        assign (fr::SpkRole::Trr, CT::topRearRight);

        // ITU 9.1.6 aliases when Atmos-named types are absent.
        if (host[(int) fr::SpkRole::Lss] < 0)
            assign (fr::SpkRole::Lss, CT::leftSurround);
        if (host[(int) fr::SpkRole::Rss] < 0)
            assign (fr::SpkRole::Rss, CT::rightSurround);
        if (host[(int) fr::SpkRole::Lw] < 0)
            assign (fr::SpkRole::Lw, CT::leftCentre);
        if (host[(int) fr::SpkRole::Rw] < 0)
            assign (fr::SpkRole::Rw, CT::rightCentre);
    }

    bool isNineOneSix (const juce::AudioChannelSet& s)
    {
        return s == juce::AudioChannelSet::create9point1point6()
            || s == juce::AudioChannelSet::create9point1point6ITU();
    }
}

bool FullReflectionReverbProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out == juce::AudioChannelSet::stereo())
        return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();

    if (isNineOneSix (out))
        return in == out
            || in == juce::AudioChannelSet::stereo()
            || in == juce::AudioChannelSet::mono();

    return false;
}

void FullReflectionReverbProcessor::applyImmersiveRouting() noexcept
{
    hostMap_.fill (-1);
    inMixW_.fill (0.0f);

    const auto out = getBusesLayout().getMainOutputChannelSet();
    const auto in  = getBusesLayout().getMainInputChannelSet();

    if (isNineOneSix (out) || out.size() >= 16)
    {
        float w[fr::kMaxSpeakers * fr::FdnReverb::kLines];
        fr::fillFdnDecode916 (w);
        fdn_.setSurroundDecode (w, fr::kMaxSpeakers);
        fillHostMap (out, hostMap_);
    }
    else
    {
        fdn_.setSurroundDecode (nullptr, 0);
    }

    for (int i = 0; i < in.size() && i < (int) inMixW_.size(); ++i)
    {
        const auto t = in.getTypeOfChannel (i);
        if (t == juce::AudioChannelSet::left || t == juce::AudioChannelSet::right)
            inMixW_[(size_t) i] = 0.707f;
        else if (t == juce::AudioChannelSet::centre)
            inMixW_[(size_t) i] = 1.0f;
        else if (t == juce::AudioChannelSet::LFE)
            inMixW_[(size_t) i] = 0.0f;
        else if (t == juce::AudioChannelSet::wideLeft || t == juce::AudioChannelSet::wideRight
                 || t == juce::AudioChannelSet::leftCentre || t == juce::AudioChannelSet::rightCentre)
            inMixW_[(size_t) i] = 0.60f;
        else if (t == juce::AudioChannelSet::topFrontLeft || t == juce::AudioChannelSet::topFrontRight
                 || t == juce::AudioChannelSet::topSideLeft || t == juce::AudioChannelSet::topSideRight
                 || t == juce::AudioChannelSet::topRearLeft || t == juce::AudioChannelSet::topRearRight)
            inMixW_[(size_t) i] = 0.40f;
        else
            inMixW_[(size_t) i] = 0.50f;
    }

    if (in.size() <= 2)
    {
        inMixW_[0] = in.size() == 1 ? 1.0f : 0.5f;
        if (in.size() > 1)
            inMixW_[1] = 0.5f;
    }
}

void FullReflectionReverbProcessor::numChannelsChanged()
{
    applyImmersiveRouting();
    geometryDirty_.store (true, std::memory_order_release);
}

void FullReflectionReverbProcessor::processorLayoutsChanged()
{
    applyImmersiveRouting();
    geometryDirty_.store (true, std::memory_order_release);
}

void FullReflectionReverbProcessor::processSurround (juce::AudioBuffer<float>& buffer,
                                                     int n, int nIn, int nOut)
{
    const int chunk = juce::jmin (n, (int) inScratch_.size());
    float* earlyPtr[fr::kMaxSpeakers];
    float* latePtr[fr::kMaxSpeakers];
    for (int c = 0; c < fr::kMaxSpeakers; ++c)
    {
        earlyPtr[c] = earlyN_[(size_t) c].data();
        latePtr[c] = lateN_[(size_t) c].data();
    }

    int done = 0;
    while (done < n)
    {
        const int m = juce::jmin (chunk, n - done);

        for (int i = 0; i < m; ++i)
        {
            float s = 0.0f;
            for (int ch = 0; ch < nIn; ++ch)
                s += buffer.getReadPointer (ch)[done + i] * inMixW_[(size_t) ch];
            inScratch_[(size_t) i] = s;
        }

        ism_.processSpeakers (inScratch_.data(), earlyPtr, fr::kMaxSpeakers, m);

        for (int i = 0; i < m; ++i)
        {
            float e = 0.0f;
            int k = 0;
            for (int c = 0; c < fr::kMaxSpeakers; ++c)
            {
                if (c == (int) fr::SpkRole::LFE)
                    continue;
                e += earlyN_[(size_t) c][(size_t) i];
                ++k;
            }
            inScratch_[(size_t) i] += 0.16f * (k > 0 ? e / (float) k : 0.0f);
        }

        fdn_.processSurround (inScratch_.data(), latePtr, fr::kMaxSpeakers, m);

        for (int i = 0; i < m; ++i)
        {
            const float dw = dryWetSm_.getNextValue();
            const float mix = mixSm_.getNextValue();
            const float g = gainSm_.getNextValue();

            for (int host = 0; host < nOut; ++host)
            {
                const float dry = host < nIn ? buffer.getReadPointer (host)[done + i] : 0.0f;
                buffer.getWritePointer (host)[done + i] = dry * (1.0f - dw) * g;
            }

            for (int role = 0; role < fr::kMaxSpeakers; ++role)
            {
                const int host = hostMap_[(size_t) role];
                if (host < 0 || host >= nOut)
                    continue;
                const float wet = (1.0f - mix) * earlyN_[(size_t) role][(size_t) i]
                                + mix * lateN_[(size_t) role][(size_t) i];
                buffer.getWritePointer (host)[done + i] += wet * dw * g;
            }
        }

        done += m;
    }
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

    if (nOut > 2)
    {
        processSurround (buffer, n, nIn, nOut);
        return;
    }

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
