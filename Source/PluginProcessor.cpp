#include "PluginProcessor.h"

#include <algorithm>
#if ! defined (FRR_DSP_BATCH1_TEST)
#include "PluginEditor.h"
#include "PlanEditor.h"
#endif
#include "UiMode.h"
#include "FactoryPresets.h"
#include "FanWrapPresets.h"
#include "Materials.h"
#include "PlanGeometry.h"
#include "RoomSizePresets.h"

namespace
{
    constexpr const char* kGeometryIds[] = {
        IDs::roomWidth, IDs::roomDepth, IDs::roomHeight,
        IDs::srcX, IDs::srcY, IDs::srcZ,
        IDs::lisX, IDs::lisY, IDs::lisZ,
        IDs::ismOrder, IDs::wallBeta, IDs::randomizeIsm,
        IDs::wallBetaL, IDs::wallBetaR, IDs::wallBetaF, IDs::wallBetaB,
        IDs::wallBetaFloor, IDs::wallBetaCeil, IDs::airAbsorption,
        IDs::planShape, IDs::ceilingType,
        IDs::ceilingFocus, IDs::ceilingAim,
        IDs::scatter,
        IDs::matL, IDs::matR, IDs::matF, IDs::matB, IDs::matFloor, IDs::matCeil
    };

    constexpr const char* kLateIds[] = {
        IDs::rt60, IDs::hfDamping, IDs::preDelay,
        IDs::modulation, IDs::lateWidth,
        IDs::t60Lo, IDs::t60Hi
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
    c.immersive = immersiveKind_;
    c.planShape = (fr::PlanShape) juce::jlimit (0, fr::kNumPlanShapes - 1,
                                               juce::roundToInt (readParam (IDs::planShape)));
    c.ceilingType = (fr::CeilingType) juce::jlimit (0, fr::kNumCeilingTypes - 1,
                                                   juce::roundToInt (readParam (IDs::ceilingType)));
    c.ceilingFocus = readParam (IDs::ceilingFocus);
    c.ceilingAim = readParam (IDs::ceilingAim);
    c.scatter = readParam (IDs::scatter);
    c.faceMaterial[0] = juce::roundToInt (readParam (IDs::matL));
    c.faceMaterial[1] = juce::roundToInt (readParam (IDs::matR));
    c.faceMaterial[2] = juce::roundToInt (readParam (IDs::matF));
    c.faceMaterial[3] = juce::roundToInt (readParam (IDs::matB));
    c.faceMaterial[4] = juce::roundToInt (readParam (IDs::matFloor));
    c.faceMaterial[5] = juce::roundToInt (readParam (IDs::matCeil));
    return c;
}

fr::FdnConfig FullReflectionReverbProcessor::currentFdnConfig (float handoffSec, float handoffGain) const
{
    fr::FdnConfig c;
    c.sampleRate = (float) sampleRate_;
    c.rt60 = readParam (IDs::rt60);
    c.hfDamping = readParam (IDs::hfDamping);
    c.modulation = readParam (IDs::modulation);
    c.lateWidth = readParam (IDs::lateWidth);
    c.predelaySeconds = readParam (IDs::preDelay) * 0.001f;
    c.handoffSeconds = handoffSec;
    c.handoffGain = handoffGain;
    c.roomMean = (readParam (IDs::roomWidth) + readParam (IDs::roomDepth) + readParam (IDs::roomHeight)) / 3.0f;
    c.ceilingColor = fr::ceilingFdnColor ((fr::CeilingType) juce::jlimit (
        0, fr::kNumCeilingTypes - 1, juce::roundToInt (readParam (IDs::ceilingType))));
    fr::FaceMaterial mats[(int) fr::WallFace::Count] = {
        fr::clampFaceMaterial (juce::roundToInt (readParam (IDs::matL))),
        fr::clampFaceMaterial (juce::roundToInt (readParam (IDs::matR))),
        fr::clampFaceMaterial (juce::roundToInt (readParam (IDs::matF))),
        fr::clampFaceMaterial (juce::roundToInt (readParam (IDs::matB))),
        fr::clampFaceMaterial (juce::roundToInt (readParam (IDs::matFloor))),
        fr::clampFaceMaterial (juce::roundToInt (readParam (IDs::matCeil)))
    };
    // G: T60(f) = host tilt × mean face material. Neutral+1 = identity. Not Focus/Aim.
    c.t60HiRatio = readParam (IDs::t60Hi) * fr::meanMaterialT60Hi (mats);
    c.t60LoRatio = readParam (IDs::t60Lo) * fr::meanMaterialT60Lo (mats);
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
    setFloatParam (IDs::wallBetaL,     0.98f);
    setFloatParam (IDs::wallBetaR,     0.98f);
    setFloatParam (IDs::wallBetaF,     0.98f);
    setFloatParam (IDs::wallBetaB,     0.98f);
    setFloatParam (IDs::wallBetaFloor, 0.98f);
    setFloatParam (IDs::wallBetaCeil,  0.98f);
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
    setFloatParam (IDs::wallBetaL,     0.98f);
    setFloatParam (IDs::wallBetaR,     0.98f);
    setFloatParam (IDs::wallBetaF,     0.98f);
    setFloatParam (IDs::wallBetaB,     0.98f);
    setFloatParam (IDs::wallBetaFloor, 0.98f);
    setFloatParam (IDs::wallBetaCeil,  0.98f);
}

void FullReflectionReverbProcessor::setAllFaceMaterials (int materialIndex)
{
    const int index = juce::jlimit (0, fr::kNumFaceMaterials - 1, materialIndex);
    setChoiceIndex (IDs::matL, index);
    setChoiceIndex (IDs::matR, index);
    setChoiceIndex (IDs::matF, index);
    setChoiceIndex (IDs::matB, index);
    setChoiceIndex (IDs::matFloor, index);
    setChoiceIndex (IDs::matCeil, index);
}

void FullReflectionReverbProcessor::applyFactoryPreset (int index)
{
    if (index < 0 || index >= fr::kNumFactoryPresets)
        return;

    program_ = index;
    const auto& preset = fr::kFactoryPresets[index];

    auto setIf = [this] (const char* id, float value)
    {
        if (value > fr::kPresetSkip + 1.0f)
            setFloatParam (id, value);
    };

    if (preset.resetDefaults)
    {
        setFloatParam (IDs::roomWidth, 6.0f);
        setFloatParam (IDs::roomDepth, 4.0f);
        setFloatParam (IDs::roomHeight, 3.0f);
        setFloatParam (IDs::srcX, 2.0f);
        setFloatParam (IDs::srcY, 1.5f);
        setFloatParam (IDs::srcZ, 1.6f);
        setFloatParam (IDs::lisX, 4.5f);
        setFloatParam (IDs::lisY, 2.8f);
        setFloatParam (IDs::lisZ, 1.6f);
        setFloatParam (IDs::ismOrder, 3.0f);
        setFloatParam (IDs::wallBeta, 0.98f);
        setFloatParam (IDs::wallBetaL, 0.98f);
        setFloatParam (IDs::wallBetaR, 0.98f);
        setFloatParam (IDs::wallBetaF, 0.98f);
        setFloatParam (IDs::wallBetaB, 0.98f);
        setFloatParam (IDs::wallBetaFloor, 0.98f);
        setFloatParam (IDs::wallBetaCeil, 0.98f);
        setFloatParam (IDs::airAbsorption, 0.0012f);
        setChoiceIndex (IDs::planShape, (int) fr::PlanShape::shoeBox);
        setChoiceIndex (IDs::ceilingType, (int) fr::CeilingType::flat);
        setFloatParam (IDs::ceilingFocus, 0.50f);
        setFloatParam (IDs::ceilingAim, 0.40f);
        setFloatParam (IDs::fdnInject, 1.0f);
        setFloatParam (IDs::t60Lo, 1.0f);
        setFloatParam (IDs::t60Hi, 1.0f);
        setFloatParam (IDs::outputGain, 0.0f);
        setAllFaceMaterials (0);
        if (auto* randomize = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (IDs::randomizeIsm)))
        {
            randomize->beginChangeGesture();
            randomize->setValueNotifyingHost (1.0f);
            randomize->endChangeGesture();
        }
    }
    else if (preset.sizeKey != nullptr)
    {
        applyRoomSizePreset (fr::indexOfRoomSizePreset (preset.sizeKey));
    }
    else if (preset.fanKey != nullptr)
    {
        applyFanWrapPreset (fr::indexOfFanWrapPreset (preset.fanKey));
    }

    setFloatParam (IDs::earlyLateMix, fr::kDefaultEarlyLateMix);
    setFloatParam (IDs::dryWet, fr::kDefaultDryWet);
    setIf (IDs::rt60, preset.rt60);
    setIf (IDs::hfDamping, preset.hfDamping);
    setIf (IDs::scatter, preset.scatter);
    setIf (IDs::modulation, preset.modulation);
    setIf (IDs::lateWidth, preset.lateWidth);
    setIf (IDs::preDelay, preset.preDelayMs);
    setIf (IDs::earlyLevel, preset.earlyDb);
    setIf (IDs::lateLevel, preset.lateDb);
    if (preset.resetDefaults)
    {
        setFloatParam (IDs::rt60, fr::kDefaultRt60);
        setFloatParam (IDs::hfDamping, fr::kDefaultHfDamping);
        setFloatParam (IDs::scatter, fr::kDefaultScatter);
        setFloatParam (IDs::modulation, fr::kDefaultModulation);
        setFloatParam (IDs::lateWidth, fr::kDefaultLateWidth);
        setFloatParam (IDs::preDelay, 8.0f);
        setFloatParam (IDs::earlyLevel, 0.0f);
        setFloatParam (IDs::lateLevel, 0.0f);
    }
    if (preset.material >= 0)
        setAllFaceMaterials (preset.material);
}

int FullReflectionReverbProcessor::getNumPrograms()
{
    return fr::kNumFactoryPresets;
}

int FullReflectionReverbProcessor::getCurrentProgram()
{
    return program_;
}

void FullReflectionReverbProcessor::setCurrentProgram (int index)
{
    applyFactoryPreset (index);
}

const juce::String FullReflectionReverbProcessor::getProgramName (int index)
{
    if (index < 0 || index >= fr::kNumFactoryPresets)
        return {};
    return fr::kFactoryPresets[index].name;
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

    const auto shape = (fr::PlanShape) juce::jlimit (0, fr::kNumPlanShapes - 1,
                                                    juce::roundToInt (readParam (IDs::planShape)));
    if (fr::planGeo::usesPolygonalIsm (shape))
    {
        auto writeXY = [this] (const char* id, float value)
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
            if (p == nullptr)
                return;
            if (std::abs (readParam (id) - value) <= 1.0e-4f)
                return;
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        };
        float sx = readParam (IDs::srcX), sy = readParam (IDs::srcY);
        if (fr::planGeo::clampIntoPlan (shape, lx, ly, sx, sy))
        {
            writeXY (IDs::srcX, sx);
            writeXY (IDs::srcY, sy);
        }
        float lx2 = readParam (IDs::lisX), ly2 = readParam (IDs::lisY);
        if (fr::planGeo::clampIntoPlan (shape, lx, ly, lx2, ly2))
        {
            writeXY (IDs::lisX, lx2);
            writeXY (IDs::lisY, ly2);
        }
    }
}

void FullReflectionReverbProcessor::rebuildEarly() noexcept
{
    clampPositionsToRoom();

    auto built = fr::ImageSourceEngine::buildTaps (currentIsmConfig());
    ism_.publish (built);

    auto fdnCfg = currentFdnConfig (built.lateHandoffSeconds, built.lateHandoffGain);
    fdnCfg.takeoverSeconds = built.takeoverSeconds;
    const bool scaleChanged = std::abs (fdnCfg.roomMean - fdnRoomMean_) > 1.0e-3f
                              || std::abs (fdnCfg.sampleRate - fdnScaleFs_) > 0.5f;
    if (scaleChanged)
    {
        fdn_.applyRoomScale (fdnCfg);
        fdnRoomMean_ = fdnCfg.roomMean;
        fdnScaleFs_ = fdnCfg.sampleRate;
    }
    else
    {
        // Src / listener / Shape / Ceiling / β: ISM swap + queued FDN params.
        fdn_.queueConfig (fdnCfg);
    }
}

void FullReflectionReverbProcessor::applyLateConfig() noexcept
{
    const float fade0 = ism_.publishedHandoffSeconds();
    const float tMix = fade0 + 0.009f; // fade is 18 ms, centred on tMix
    const float gain = fr::handoffGainFromEdr (tMix, ism_.publishedHandoffBandEnergy(),
                                              readParam (IDs::rt60));
    auto fdnCfg = currentFdnConfig (fade0, gain);
    fdnCfg.takeoverSeconds = ism_.publishedTakeoverSeconds();
    fdn_.setConfig (fdnCfg); // no allocation — safe on the audio thread
}

void FullReflectionReverbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sampleRate_ = sampleRate;
    maxBlock_ = juce::jmax (samplesPerBlock, 32);

    ism_.prepare (sampleRate, 1.80f);
    fdn_.prepare (sampleRate);
    smear_.prepare (sampleRate);
    erBlur_.prepare (sampleRate);
    lateDiff_.prepare (sampleRate);
    bedDiff_.prepare (sampleRate);
    applyImmersiveRouting();
    rebuildEarly();
    // C1: FdnConfig struct defaults (rt60 2.5 / hf 0.35 / mod 0 / width 1)
    // must not survive prepare. Restored state is already in the APVTS.
    applyLateConfig();

    const double ramp = 0.03;
    dryWetSm_.reset (sampleRate, ramp);
    mixSm_.reset (sampleRate, ramp);
    earlySm_.reset (sampleRate, ramp);
    lateSm_.reset (sampleRate, ramp);
    gainSm_.reset (sampleRate, ramp);
    settingSm_.reset (sampleRate, ramp);
    bypassSm_.reset (sampleRate, 0.015);
    dryWetSm_.setCurrentAndTargetValue (readParam (IDs::dryWet));
    mixSm_.setCurrentAndTargetValue (readParam (IDs::earlyLateMix));
    earlySm_.setCurrentAndTargetValue (fr::dbToGain (readParam (IDs::earlyLevel)));
    lateSm_.setCurrentAndTargetValue (fr::dbToGain (readParam (IDs::lateLevel)));
    gainSm_.setCurrentAndTargetValue (fr::dbToGain (readParam (IDs::outputGain)));
    settingSm_.setCurrentAndTargetValue (wetSettingTarget());
    bypassSm_.setCurrentAndTargetValue (readParam (IDs::bypass) >= 0.5f ? 1.0f : 0.0f);
    audioSmooth_ = 1.0f - std::exp (-1.0f / ((float) sampleRate * 0.020f));
    kEarlySm_ = fr::earlyWetGain (readParam (IDs::scatter));
    injSm_ = ism_.publishedInjectScale() * readParam (IDs::fdnInject);
    erPredelay_.prepare (sampleRate);
    wetHp_.setSampleRate (sampleRate);
    for (auto& s : wetHpState_)
        s.reset();

    geometryDirty_.store (false);
    lateDirty_.store (false);
}

void FullReflectionReverbProcessor::releaseResources()
{
    ism_.reset();
    fdn_.reset();
    erPredelay_.reset();
    smear_.reset();
    erBlur_.reset();
    lateDiff_.reset();
    bedDiff_.reset();
    for (auto& s : wetHpState_)
        s.reset();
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

    juce::AudioChannelSet::ChannelType juceType (fr::SpkRole role)
    {
        using CT = juce::AudioChannelSet::ChannelType;
        switch (role)
        {
            case fr::SpkRole::L:   return CT::left;
            case fr::SpkRole::R:   return CT::right;
            case fr::SpkRole::C:   return CT::centre;
            case fr::SpkRole::LFE: return CT::LFE;
            case fr::SpkRole::Lss: return CT::leftSurroundSide;
            case fr::SpkRole::Rss: return CT::rightSurroundSide;
            case fr::SpkRole::Lsr: return CT::leftSurroundRear;
            case fr::SpkRole::Rsr: return CT::rightSurroundRear;
            case fr::SpkRole::Lw:  return CT::wideLeft;
            case fr::SpkRole::Rw:  return CT::wideRight;
            case fr::SpkRole::Tfl: return CT::topFrontLeft;
            case fr::SpkRole::Tfr: return CT::topFrontRight;
            case fr::SpkRole::Tsl: return CT::topSideLeft;
            case fr::SpkRole::Tsr: return CT::topSideRight;
            case fr::SpkRole::Trl: return CT::topRearLeft;
            case fr::SpkRole::Trr: return CT::topRearRight;
            case fr::SpkRole::Hc:  return CT::topFrontCentre;
            case fr::SpkRole::Vog: return CT::topMiddle;
            case fr::SpkRole::Count: break;
        }
        return CT::unknown;
    }

    juce::AudioChannelSet makeAuro131Set()
    {
        using CT = juce::AudioChannelSet::ChannelType;
        // Public API only — AudioChannelSet(initializer_list) is private (Xcode / JUCE 8).
        juce::Array<CT> chans;
        const CT list[] = {
            CT::left, CT::right, CT::centre, CT::LFE,
            CT::leftSurround, CT::rightSurround,
            CT::leftSurroundRear, CT::rightSurroundRear,
            CT::topFrontLeft, CT::topFrontRight,
            CT::topRearLeft, CT::topRearRight,
            CT::topFrontCentre, CT::topMiddle
        };
        for (auto c : list)
            chans.add (c);
        return juce::AudioChannelSet::channelSetWithChannels (chans);
    }

    void fillHostMap (const fr::SpeakerLayout& layout, const juce::AudioChannelSet& set,
                      std::array<int, fr::kMaxSpeakers>& host)
    {
        using CT = juce::AudioChannelSet::ChannelType;
        host.fill (-1);
        for (int i = 0; i < layout.count && i < fr::kMaxSpeakers; ++i)
        {
            const auto t = juceType (layout.spk[i].role);
            int idx = channelIndexOf (set, t);
            if (idx < 0)
            {
                if (layout.spk[i].role == fr::SpkRole::Lss)
                    idx = channelIndexOf (set, CT::leftSurround);
                else if (layout.spk[i].role == fr::SpkRole::Rss)
                    idx = channelIndexOf (set, CT::rightSurround);
                else if (layout.spk[i].role == fr::SpkRole::Lsr)
                    idx = channelIndexOf (set, CT::leftSurround);
                else if (layout.spk[i].role == fr::SpkRole::Rsr)
                    idx = channelIndexOf (set, CT::rightSurround);
                else if (layout.spk[i].role == fr::SpkRole::Lw)
                    idx = channelIndexOf (set, CT::leftCentre);
                else if (layout.spk[i].role == fr::SpkRole::Rw)
                    idx = channelIndexOf (set, CT::rightCentre);
            }
            host[(size_t) i] = idx;
        }
    }

    bool isNineOneSix (const juce::AudioChannelSet& s)
    {
        return s == juce::AudioChannelSet::create9point1point6()
            || s == juce::AudioChannelSet::create9point1point6ITU();
    }

    bool isAuro131 (const juce::AudioChannelSet& s)
    {
        if (s == makeAuro131Set())
            return true;
        return s.size() == 14
            && channelIndexOf (s, juce::AudioChannelSet::LFE) >= 0
            && channelIndexOf (s, juce::AudioChannelSet::topFrontCentre) >= 0
            && channelIndexOf (s, juce::AudioChannelSet::topMiddle) >= 0
            && channelIndexOf (s, juce::AudioChannelSet::left) >= 0
            && channelIndexOf (s, juce::AudioChannelSet::topSideLeft) < 0;
    }

    bool isFoa (const juce::AudioChannelSet& s)
    {
        return s == juce::AudioChannelSet::ambisonic (1)
            || s.getAmbisonicOrder() == 1;
    }

    bool isHoa2 (const juce::AudioChannelSet& s)
    {
        return s == juce::AudioChannelSet::ambisonic (2)
            || s.getAmbisonicOrder() == 2;
    }

    bool isHoa3 (const juce::AudioChannelSet& s)
    {
        return s == juce::AudioChannelSet::ambisonic (3)
            || s.getAmbisonicOrder() == 3;
    }

    bool isAmbisonicBus (const juce::AudioChannelSet& s)
    {
        return isFoa (s) || isHoa2 (s) || isHoa3 (s);
    }

    bool isAmbisonicAcnAboveW (juce::AudioChannelSet::ChannelType t)
    {
        using CT = juce::AudioChannelSet::ChannelType;
        switch (t)
        {
            case CT::ambisonicACN1:  case CT::ambisonicACN2:  case CT::ambisonicACN3:
            case CT::ambisonicACN4:  case CT::ambisonicACN5:  case CT::ambisonicACN6:
            case CT::ambisonicACN7:  case CT::ambisonicACN8:  case CT::ambisonicACN9:
            case CT::ambisonicACN10: case CT::ambisonicACN11: case CT::ambisonicACN12:
            case CT::ambisonicACN13: case CT::ambisonicACN14: case CT::ambisonicACN15:
                return true;
            default:
                return false;
        }
    }

    void fillHoaHostMap (const juce::AudioChannelSet& set, int nCh,
                         std::array<int, fr::kMaxSpeakers>& host)
    {
        using CT = juce::AudioChannelSet::ChannelType;
        host.fill (-1);
        // ACN types are not a contiguous enum (gap at topSide L/R). List them explicitly.
        const CT acn[fr::kMaxHoaChannels] = {
            CT::ambisonicACN0,  CT::ambisonicACN1,  CT::ambisonicACN2,  CT::ambisonicACN3,
            CT::ambisonicACN4,  CT::ambisonicACN5,  CT::ambisonicACN6,  CT::ambisonicACN7,
            CT::ambisonicACN8,  CT::ambisonicACN9,  CT::ambisonicACN10, CT::ambisonicACN11,
            CT::ambisonicACN12, CT::ambisonicACN13, CT::ambisonicACN14, CT::ambisonicACN15
        };
        const int n = juce::jlimit (0, fr::kMaxHoaChannels, nCh);
        for (int i = 0; i < n; ++i)
        {
            int idx = channelIndexOf (set, acn[i]);
            host[(size_t) i] = idx >= 0 ? idx : i;
        }
    }

    fr::ImmersiveLayout immersiveOf (const juce::AudioChannelSet& out)
    {
        if (out == juce::AudioChannelSet::create9point1point6ITU())
            return fr::ImmersiveLayout::itu916;
        if (out == juce::AudioChannelSet::create9point1point6() || isNineOneSix (out))
            return fr::ImmersiveLayout::atmos916;
        if (isAuro131 (out))
            return fr::ImmersiveLayout::auro131;
        // HOA3 is also 16 channels — only match public ambisonic(3), never 9.1.6.
        if (isHoa3 (out))
            return fr::ImmersiveLayout::hoa3;
        if (isHoa2 (out))
            return fr::ImmersiveLayout::hoa2;
        if (isFoa (out))
            return fr::ImmersiveLayout::foa;
        return fr::ImmersiveLayout::stereo;
    }
}

bool FullReflectionReverbProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out == juce::AudioChannelSet::stereo())
        return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();

    if (isNineOneSix (out) || isAuro131 (out) || isAmbisonicBus (out))
        return in == out
            || in == juce::AudioChannelSet::stereo()
            || in == juce::AudioChannelSet::mono();

    return false;
}

void FullReflectionReverbProcessor::applyImmersiveRouting() noexcept
{
    hostMap_.fill (-1);
    inMixW_.fill (0.0f);
    dryMono_.fill (0.0f);
    dryL_.fill (0.0f);
    dryR_.fill (0.0f);
    dryEncoded_ = false;

    const auto out = getBusesLayout().getMainOutputChannelSet();
    const auto in  = getBusesLayout().getMainInputChannelSet();

    immersiveKind_ = immersiveOf (out);
    const auto layout = fr::layoutFor (immersiveKind_);
    layoutCount_ = layout.count;
    lfeIndex_ = layout.lfeIndex;
    hoaMimo_ = false;
    fdn_.setSurroundEncode (nullptr, 0);
    fdn_.setLateWidthAmbisonic (fr::isAmbisonicKind (immersiveKind_));

    if (immersiveKind_ == fr::ImmersiveLayout::atmos916
        || immersiveKind_ == fr::ImmersiveLayout::itu916)
    {
        float w[16 * fr::FdnReverb::kLines];
        fr::fillFdnDecode916 (w);
        fdn_.setSurroundDecode (w, 16);
        fillHostMap (layout, out, hostMap_);
    }
    else if (immersiveKind_ == fr::ImmersiveLayout::auro131)
    {
        float w[14 * fr::FdnReverb::kLines];
        fr::fillFdnDecodeAuro131 (w);
        fdn_.setSurroundDecode (w, 14);
        fillHostMap (layout, out, hostMap_);
    }
    else if (immersiveKind_ == fr::ImmersiveLayout::foa)
    {
        float w[fr::kFoaChannels * fr::FdnReverb::kLines];
        fr::fillFdnDecodeFoa (w);
        fdn_.setSurroundDecode (w, fr::kFoaChannels);
        float enc[fr::kFoaChannels * fr::FdnReverb::kLines];
        fr::fillFdnEncodeHoa (1, enc);
        fdn_.setSurroundEncode (enc, fr::kFoaChannels);
        layoutCount_ = fr::kFoaChannels;
        lfeIndex_ = -1;
        hoaMimo_ = true;
        fillHoaHostMap (out, fr::kFoaChannels, hostMap_);
    }
    else if (immersiveKind_ == fr::ImmersiveLayout::hoa2
             || immersiveKind_ == fr::ImmersiveLayout::hoa3)
    {
        const int order = fr::hoaOrderOf (immersiveKind_);
        const int nCh = fr::hoaChannelCount (immersiveKind_);
        float w[fr::kMaxHoaChannels * fr::FdnReverb::kLines];
        fr::fillFdnDecodeHoa (order, w);
        fdn_.setSurroundDecode (w, nCh);
        float enc[fr::kMaxHoaChannels * fr::FdnReverb::kLines];
        fr::fillFdnEncodeHoa (order, enc);
        fdn_.setSurroundEncode (enc, nCh);
        layoutCount_ = nCh;
        lfeIndex_ = -1;
        hoaMimo_ = true;
        fillHoaHostMap (out, nCh, hostMap_);
    }
    else
    {
        fdn_.setSurroundDecode (nullptr, 0);
        fdn_.setSurroundEncode (nullptr, 0);
        hostMap_.fill (-1);
        layoutCount_ = 0;
        lfeIndex_ = -1;
        hoaMimo_ = false;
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
                 || t == juce::AudioChannelSet::topRearLeft || t == juce::AudioChannelSet::topRearRight
                 || t == juce::AudioChannelSet::topFrontCentre || t == juce::AudioChannelSet::topMiddle)
            inMixW_[(size_t) i] = 0.40f;
        else if (t == juce::AudioChannelSet::ambisonicACN0)
            inMixW_[(size_t) i] = 1.0f;
        else if (isAmbisonicAcnAboveW (t))
            inMixW_[(size_t) i] = 0.0f;
        else
            inMixW_[(size_t) i] = 0.50f;
    }

    if (fr::isAmbisonicKind (immersiveKind_))
    {
        const int order = fr::hoaOrderOf (immersiveKind_);
        const int nCh = fr::hoaChannelCount (immersiveKind_);
        float encL[fr::kMaxHoaChannels] {};
        float encR[fr::kMaxHoaChannels] {};
        float dx = 0.0f, dy = 0.0f, dz = 0.0f;
        fr::azElToRoomDir (30.0f, 0.0f, dx, dy, dz);
        fr::encodeHoaAcnSn3d (order, dx, dy, dz, encL);
        fr::azElToRoomDir (-30.0f, 0.0f, dx, dy, dz);
        fr::encodeHoaAcnSn3d (order, dx, dy, dz, encR);
        constexpr float kPan = 0.70710678118f; // equal-power, two virtual sources
        for (int acn = 0; acn < nCh; ++acn)
        {
            const int host = hostMap_[(size_t) acn];
            if (host < 0 || host >= fr::kMaxSpeakers)
                continue;
            dryL_[(size_t) host] = kPan * encL[acn];
            dryR_[(size_t) host] = kPan * encR[acn];
            if (acn == 0)
                dryMono_[(size_t) host] = 1.0f; // SN3D W only
        }
        dryEncoded_ = true;
    }
    else if (layoutCount_ > 0)
    {
        int hL = -1, hR = -1, hC = -1;
        for (int s = 0; s < layout.count && s < fr::kMaxSpeakers; ++s)
        {
            const int h = hostMap_[(size_t) s];
            if (layout.spk[s].role == fr::SpkRole::L)
                hL = h;
            else if (layout.spk[s].role == fr::SpkRole::R)
                hR = h;
            else if (layout.spk[s].role == fr::SpkRole::C)
                hC = h;
        }
        auto put = [] (std::array<float, fr::kMaxSpeakers>& g, int h, float v)
        {
            if (h >= 0 && h < fr::kMaxSpeakers)
                g[(size_t) h] = v;
        };
        put (dryL_, hL, 1.0f);
        put (dryR_, hR, 1.0f);
        if (hC >= 0)
            put (dryMono_, hC, 1.0f);
        else
        {
            constexpr float kEq = 0.70710678118f;
            put (dryMono_, hL, kEq);
            put (dryMono_, hR, kEq);
        }
        dryEncoded_ = true;
    }

    if (in.size() <= 2)
    {
        inMixW_[0] = in.size() == 1 ? 1.0f : 0.5f;
        if (in.size() > 1)
            inMixW_[1] = 0.5f;
    }
    else if (isAmbisonicBus (in))
    {
        inMixW_.fill (0.0f);
        const int wCh = channelIndexOf (in, juce::AudioChannelSet::ambisonicACN0);
        if (wCh >= 0)
            inMixW_[(size_t) wCh] = 1.0f;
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

float FullReflectionReverbProcessor::dryAtHost (int host, int nIn, float in0, float in1,
                                                float passthrough) const noexcept
{
    if (dryEncoded_ && nIn <= 2)
    {
        if (host < 0 || host >= fr::kMaxSpeakers)
            return 0.0f;
        if (nIn <= 1)
            return dryMono_[(size_t) host] * in0;
        return dryL_[(size_t) host] * in0 + dryR_[(size_t) host] * in1;
    }
    return passthrough;
}

void FullReflectionReverbProcessor::ErPredelay::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    fadeLen = std::max (1, (int) std::lround (0.020 * sr));
    int need = (int) (0.105 * sr) + 8;
    int m = 1;
    while (m < need)
        m <<= 1;
    mask = m - 1;
    buf.assign ((size_t) m * (size_t) fr::kMaxSpeakers, 0.0f);
    write = 0;
    primed = false;
    fadeLeft = 0;
    fromG = 1.0f;
    auxG = 0.0f;
}

void FullReflectionReverbProcessor::ErPredelay::reset() noexcept
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    write = 0;
    primed = false;
    fadeLeft = 0;
    fromG = 1.0f;
    auxG = 0.0f;
}

void FullReflectionReverbProcessor::ErPredelay::process (float** ch, int nCh, int n, float delaySec) noexcept
{
    if (ch == nullptr || nCh <= 0 || n <= 0 || buf.empty())
        return;
    const float target = fr::clampf (delaySec, 0.0f, 0.10f) * (float) sr;
    if (! primed)
    {
        fromS = toS = target;
        fromG = 1.0f;
        auxG = 0.0f;
        primed = true;
        fadeLeft = 0;
    }
    else if (fadeLeft > 0 && std::abs (target - toS) > 0.5f)
    {
        // The fade is a blend of two reads. Restarting from only the
        // energy-weighted delay (or from the old destination) does not
        // match that blend, so the next sample steps. Freeze the blend
        // that is playing now and crossfade from it to the new target.
        const float t = 1.0f - (float) fadeLeft / (float) std::max (1, fadeLen);
        const float gF = std::cos (t * 1.5707963f);
        const float gT = std::sin (t * 1.5707963f);
        const float wAux = gF * auxG;
        const float wFrom = gF * fromG;
        const float wTo = gT;
        struct Tap { float d, w; };
        Tap taps[3] = { { auxS, wAux }, { fromS, wFrom }, { toS, wTo } };
        if (std::abs (taps[0].w) < std::abs (taps[1].w)) std::swap (taps[0], taps[1]);
        if (std::abs (taps[1].w) < std::abs (taps[2].w)) std::swap (taps[1], taps[2]);
        if (std::abs (taps[0].w) < std::abs (taps[1].w)) std::swap (taps[0], taps[1]);
        if (std::abs (taps[2].w) < 1.0e-4f)
        {
            auxS = taps[0].d;
            auxG = taps[0].w;
            fromS = taps[1].d;
            fromG = taps[1].w;
        }
        else
        {
            const float e1 = taps[1].w * taps[1].w;
            const float e2 = taps[2].w * taps[2].w;
            const float es = std::max (1.0e-12f, e1 + e2);
            auxS = taps[0].d;
            auxG = taps[0].w;
            fromS = (taps[1].d * e1 + taps[2].d * e2) / es;
            fromG = std::sqrt (es);
        }
        toS = target;
        fadeLeft = fadeLen;
    }
    else if (fadeLeft <= 0 && std::abs (target - toS) > 0.5f)
    {
        fromS = toS;
        fromG = 1.0f;
        auxG = 0.0f;
        toS = target;
        fadeLeft = fadeLen;
    }
    else if (fadeLeft <= 0)
    {
        toS = target;
    }
    const int cap = mask + 1;
    const int use = nCh < fr::kMaxSpeakers ? nCh : fr::kMaxSpeakers;
    auto readAt = [&] (const float* line, float d) noexcept
    {
        if (d < 1.0f)
            d = 0.0f;
        const int i0 = (int) std::floor (d);
        const float frac = d - (float) i0;
        int r0 = write - i0;
        r0 &= mask;
        int r1 = r0 - 1;
        r1 &= mask;
        return line[r0] + frac * (line[r1] - line[r0]);
    };
    for (int i = 0; i < n; ++i)
    {
        float gFrom = 0.0f, gTo = 1.0f, d0 = toS, d1 = toS;
        if (fadeLeft > 0)
        {
            const float t = 1.0f - (float) fadeLeft / (float) std::max (1, fadeLen);
            gFrom = std::cos (t * 1.5707963f);
            gTo = std::sin (t * 1.5707963f);
            d0 = fromS;
            d1 = toS;
            --fadeLeft;
        }
        for (int c = 0; c < use; ++c)
        {
            if (ch[c] == nullptr)
                continue;
            float* line = buf.data() + (size_t) c * (size_t) cap;
            const float x = ch[c][i];
            // Write first. A delay of 0 must return this sample. Reading
            // before the write returned one full buffer (~170 ms) behind.
            line[write] = x;
            float y = gTo * readAt (line, d1);
            if (gFrom > 0.0f)
            {
                y += gFrom * fromG * readAt (line, d0);
                if (auxG != 0.0f)
                    y += gFrom * auxG * readAt (line, auxS);
            }
            ch[c][i] = y;
        }
        if (fadeLeft == 0)
        {
            fromS = toS;
            fromG = 1.0f;
            auxG = 0.0f;
        }
        write = (write + 1) & mask;
    }
}

void FullReflectionReverbProcessor::processBypass (juce::AudioBuffer<float>& buffer,
                                                   int n, int nIn, int nOut)
{
    // dry/wet 0 uses the smoothed output gain and constant-power 1. Bypass
    // must write that same encoded dry, and it must keep advancing gainSm_.
    // A raw read of outputGain steps the level when Bypass is toggled
    // mid-ramp, or when the knob moved while bypassed.
    float pIn = 0.0f, pOut = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = gainSm_.getNextValue();
        const float in0 = nIn > 0 ? buffer.getReadPointer (0)[i] : 0.0f;
        const float in1 = nIn > 1 ? buffer.getReadPointer (1)[i] : 0.0f;
        pIn = std::max (pIn, std::max (std::abs (in0), std::abs (in1)));
        for (int host = 0; host < nOut; ++host)
        {
            const float pass = (host < nIn) ? buffer.getReadPointer (host)[i] : 0.0f;
            const float dry = fr::finiteOrZero (dryAtHost (host, nIn, in0, in1, pass) * g);
            buffer.getWritePointer (host)[i] = dry;
            pOut = std::max (pOut, std::abs (dry));
        }
    }
    pushPeaks (pIn, pOut, 0.0f, 0.0f);
}

fr::WetTrimBus FullReflectionReverbProcessor::wetTrimBus() const noexcept
{
    switch (immersiveKind_)
    {
        case fr::ImmersiveLayout::foa:  return fr::WetTrimBus::foa;
        case fr::ImmersiveLayout::hoa2: return fr::WetTrimBus::hoa2;
        case fr::ImmersiveLayout::hoa3: return fr::WetTrimBus::hoa3;
        case fr::ImmersiveLayout::auro131: return fr::WetTrimBus::auro;
        case fr::ImmersiveLayout::stereo: return fr::WetTrimBus::stereo;
        default: return fr::WetTrimBus::bed;
    }
}

float FullReflectionReverbProcessor::wetSettingTarget() const noexcept
{
    const float room = (readParam (IDs::roomWidth) + readParam (IDs::roomDepth)
                        + readParam (IDs::roomHeight)) / 3.0f;
    return fr::wetSettingGain (wetTrimBus(),
                               readParam (IDs::rt60),
                               readParam (IDs::earlyLateMix),
                               readParam (IDs::scatter),
                               readParam (IDs::hfDamping),
                               room);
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

        const int nSpk = juce::jmax (1, layoutCount_);
        const bool mimoIn = hoaMimo_ && nIn > 2;

        if (mimoIn)
        {
            for (int i = 0; i < m; ++i)
            {
                for (int acn = 0; acn < nSpk; ++acn)
                {
                    const int host = hostMap_[(size_t) acn];
                    hoaIn_[(size_t) acn][(size_t) i] =
                        (host >= 0 && host < nIn) ? buffer.getReadPointer (host)[done + i] : 0.0f;
                }
                inScratch_[(size_t) i] = hoaIn_[0][(size_t) i]; // ISM still a point source from W
            }
        }

        // Speaker beds inject the pre-pan mono ER (same sum as stereo).
        // Ambisonic / MIMO keep their own sends and do not use this bus.
        float* erBus = nullptr;
        if (! mimoIn && ! fr::isAmbisonicKind (immersiveKind_))
            erBus = erMono_.data();
        float* specPtr[fr::kMaxSpeakers];
        for (int c = 0; c < fr::kMaxSpeakers; ++c)
            specPtr[c] = specN_[(size_t) c].data();
        ism_.processSpeakers (inScratch_.data(), earlyPtr, nSpk,
                             diffL_.data(), lastL_.data(), m, erBus, specPtr);

        // D′: 0.16 × (ER spec + smeared diffuse + last-order spec). Not makeup.
        const float injTarget = ism_.publishedInjectScale() * readParam (IDs::fdnInject);
        const float wetS = ism_.publishedScatteredEnergy() > 1.0e-10f ? 1.0f : 0.0f;
        smear_.process (diffL_.data(), nullptr, m, wetS);
        auto nextInj = [&]() noexcept
        {
            injSm_ += audioSmooth_ * (injTarget - injSm_);
            return injSm_;
        };

        if (mimoIn)
        {
            // Scheme I: dry HOA + faded early HOA, all ACN, then MIMO encode.
            // Diffuse/last-order stay on W — not an early HOA encode.
            for (int i = 0; i < m; ++i)
            {
                const float inj = nextInj();
                for (int acn = 0; acn < nSpk; ++acn)
                    hoaIn_[(size_t) acn][(size_t) i] += inj * specN_[(size_t) acn][(size_t) i];
                hoaIn_[0][(size_t) i] += inj * (diffL_[(size_t) i] + lastL_[(size_t) i]);
            }
            const float* inPtr[fr::kMaxHoaChannels];
            for (int c = 0; c < nSpk; ++c)
                inPtr[c] = hoaIn_[(size_t) c].data();
            fdn_.processSurroundMimo (inPtr, nSpk, latePtr, nSpk, m);
        }
        else
        {
            for (int i = 0; i < m; ++i)
            {
                const float inj = nextInj();
                const float dim = inj * (diffL_[(size_t) i] + lastL_[(size_t) i]);
                if (fr::isAmbisonicKind (immersiveKind_))
                    inScratch_[(size_t) i] += inj * specN_[0][(size_t) i] + dim;
                else
                    inScratch_[(size_t) i] += inj * erMono_[(size_t) i] + dim;
            }
            fdn_.processSurround (inScratch_.data(), latePtr, nSpk, m);
        }

        // Beds only. HOA/FOA keep ACN phase; stereo process() uses lateDiff_.
        if (fr::bedLateDiffuserOnBus (immersiveKind_, nOut))
            bedDiff_.process (latePtr, nSpk, m, lfeIndex_);

        {
            float* erCh[fr::kMaxSpeakers];
            for (int s = 0; s < nSpk; ++s)
                erCh[s] = earlyN_[(size_t) s].data();
            erPredelay_.process (erCh, nSpk, m, readParam (IDs::preDelay) * 0.001f);
        }

        const float kEarlyTarget = fr::earlyWetGain (readParam (IDs::scatter));
        const float wetTrim = fr::wetLoudnessTrim (wetTrimBus());
        float pIn = 0.0f, pOut = 0.0f, pEr = 0.0f, pLate = 0.0f;
        for (int i = 0; i < m; ++i)
        {
            const float dw = dryWetSm_.getNextValue();
            const float mix = mixSm_.getNextValue();
            const float eG = earlySm_.getNextValue();
            const float lG = lateSm_.getNextValue();
            const float gOut = gainSm_.getNextValue();
            const float g = gOut * fr::dryWetConstantPower (dw);
            const float sg = settingSm_.getNextValue();
            const float b = bypassSm_.getNextValue();
            kEarlySm_ += audioSmooth_ * (kEarlyTarget - kEarlySm_);
            const float kEarly = kEarlySm_;

            const float in0 = nIn > 0 ? buffer.getReadPointer (0)[done + i] : 0.0f;
            const float in1 = nIn > 1 ? buffer.getReadPointer (1)[done + i] : 0.0f;
            pIn = std::max (pIn, std::max (std::abs (in0), std::abs (in1)));
            float drySaved[fr::kMaxSpeakers];
            for (int host = 0; host < nOut && host < fr::kMaxSpeakers; ++host)
            {
                const float pass = host < nIn ? buffer.getReadPointer (host)[done + i] : 0.0f;
                drySaved[host] = dryAtHost (host, nIn, in0, in1, pass);
                buffer.getWritePointer (host)[done + i] = drySaved[host] * (1.0f - dw) * g;
            }

            for (int spk = 0; spk < nSpk; ++spk)
            {
                const int host = hostMap_[(size_t) spk];
                const float er = fr::finiteOrZero (earlyN_[(size_t) spk][(size_t) i]);
                const float late = fr::finiteOrZero (lateN_[(size_t) spk][(size_t) i]);
                const float trim = (spk == lfeIndex_) ? 1.0f : wetTrim * sg;
                // Meters follow the post-trim buses, still before Dry/Wet.
                pEr = std::max (pEr, std::abs (er * kEarly * trim));
                pLate = std::max (pLate, std::abs (late * trim));
                if (host < 0 || host >= nOut)
                    continue;
                float wet = (1.0f - mix) * er * kEarly * eG + mix * late * lG;
                wet = wetHp_.tick (wetHpState_[(size_t) spk], wet);
                // LFE trim is 1. Other channels take the K-weight trim and the
                // knob-derived setting gain. Meters above use the same trim.
                wet *= trim;
                wet = fr::finiteOrZero (wet);
                buffer.getWritePointer (host)[done + i] += wet * dw * g;
            }
            if (b > 1.0e-6f)
            {
                for (int host = 0; host < nOut && host < fr::kMaxSpeakers; ++host)
                {
                    float* y = buffer.getWritePointer (host) + done + i;
                    *y = drySaved[host] * gOut * b + *y * (1.0f - b);
                }
            }
            for (int host = 0; host < nOut; ++host)
                pOut = std::max (pOut, std::abs (buffer.getWritePointer (host)[done + i]));
        }
        pushPeaks (pIn, pOut, pEr, pLate);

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

    // Advance the output-gain ramp on the bypass path too, so a toggle
    // cannot jump from the smoothed value to the raw knob.
    gainSm_.setTargetValue (fr::dbToGain (readParam (IDs::outputGain)));
    const float bypassTarget = readParam (IDs::bypass) >= 0.5f ? 1.0f : 0.0f;
    bypassSm_.setTargetValue (bypassTarget);
    if (bypassTarget >= 0.5f && bypassSm_.getCurrentValue() >= 0.999f)
    {
        processBypass (buffer, n, nIn, nOut);
        return;
    }

    if (geometryDirty_.exchange (false))
        triggerAsyncUpdate();
    if (lateDirty_.exchange (false))
        applyLateConfig();

    dryWetSm_.setTargetValue (readParam (IDs::dryWet));
    mixSm_.setTargetValue (readParam (IDs::earlyLateMix));
    earlySm_.setTargetValue (fr::dbToGain (readParam (IDs::earlyLevel)));
    lateSm_.setTargetValue (fr::dbToGain (readParam (IDs::lateLevel)));
    settingSm_.setTargetValue (wetSettingTarget());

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

        ism_.process (inScratch_.data(), specL_.data(), specR_.data(),
                      diffL_.data(), diffR_.data(), lastL_.data(), lastR_.data(), m,
                      earlyL_.data(), earlyR_.data());
        const float injTarget = ism_.publishedInjectScale() * readParam (IDs::fdnInject);
        const float wetS = ism_.publishedScatteredEnergy() > 1.0e-10f ? 1.0f : 0.0f;
        smear_.process (diffL_.data(), diffR_.data(), m, wetS);
        for (int i = 0; i < m; ++i)
        {
            injSm_ += audioSmooth_ * (injTarget - injSm_);
            inScratch_[(size_t) i] += injSm_ * 0.5f
                * (specL_[(size_t) i] + specR_[(size_t) i]
                   + diffL_[(size_t) i] + diffR_[(size_t) i]
                   + lastL_[(size_t) i] + lastR_[(size_t) i]);
        }
        fdn_.process (inScratch_.data(), lateL_.data(), lateR_.data(), m);
        // Independent L/R allpasses. Surround / HOA keep the tank decode.
        lateDiff_.process (lateL_.data(), lateR_.data(), m);

        // Blur the listening ER only. The inject sum above used the
        // coherent image so the 0.16 feed stays the documented one.
        erBlur_.process (earlyL_.data(), earlyR_.data(), m,
                         fr::erImageBlurAmount (readParam (IDs::scatter)));
        {
            float* erCh[2] = { earlyL_.data(), earlyR_.data() };
            erPredelay_.process (erCh, 2, m, readParam (IDs::preDelay) * 0.001f);
        }

        const float kEarlyTarget = fr::earlyWetGain (readParam (IDs::scatter));
        const float wetTrim = fr::wetLoudnessTrim (fr::WetTrimBus::stereo);
        float pIn = 0.0f, pOut = 0.0f, pEr = 0.0f, pLate = 0.0f;
        for (int i = 0; i < m; ++i)
        {
            const float dw = dryWetSm_.getNextValue();
            const float mix = mixSm_.getNextValue();
            const float gOut = gainSm_.getNextValue();
            const float g = gOut * fr::dryWetConstantPower (dw);
            const float sg = settingSm_.getNextValue();
            const float wetScale = wetTrim * sg;
            const float b = bypassSm_.getNextValue();
            kEarlySm_ += audioSmooth_ * (kEarlyTarget - kEarlySm_);
            const float kEarly = kEarlySm_;
            const float erL = fr::finiteOrZero (earlyL_[(size_t) i]);
            const float erR = fr::finiteOrZero (earlyR_[(size_t) i]);
            const float ltL = fr::finiteOrZero (lateL_[(size_t) i]);
            const float ltR = fr::finiteOrZero (lateR_[(size_t) i]);
            const float eG = earlySm_.getNextValue();
            const float lG = lateSm_.getNextValue();
            const float sumL = (1.0f - mix) * erL * kEarly * eG + mix * ltL * lG;
            const float sumR = (1.0f - mix) * erR * kEarly * eG + mix * ltR * lG;
            const float wetL = fr::finiteOrZero (wetHp_.tick (wetHpState_[0], sumL) * wetScale);
            const float wetR = fr::finiteOrZero (wetHp_.tick (wetHpState_[1], sumR) * wetScale);
            float yL = (inL[done + i] * (1.0f - dw) + wetL * dw) * g;
            float yR = (inR[done + i] * (1.0f - dw) + wetR * dw) * g;
            if (b > 1.0e-6f)
            {
                yL = inL[done + i] * gOut * b + yL * (1.0f - b);
                yR = inR[done + i] * gOut * b + yR * (1.0f - b);
            }
            outL[done + i] = yL;
            outR[done + i] = yR;
            pIn = std::max (pIn, std::max (std::abs (inL[done + i]), std::abs (inR[done + i])));
            pEr = std::max (pEr, std::max (std::abs (erL * kEarly * wetScale),
                                           std::abs (erR * kEarly * wetScale)));
            pLate = std::max (pLate, std::max (std::abs (ltL * wetScale), std::abs (ltR * wetScale)));
            pOut = std::max (pOut, std::max (std::abs (outL[done + i]), std::abs (outR[done + i])));
        }
        pushPeaks (pIn, pOut, pEr, pLate);

        done += m;
    }
}

void FullReflectionReverbProcessor::pushPeaks (float inP, float outP, float erP, float lateP) noexcept
{
    auto hold = [] (std::atomic<float>& slot, float x)
    {
        float p = slot.load (std::memory_order_relaxed) * 0.90f;
        if (x > p)
            p = x;
        slot.store (p, std::memory_order_relaxed);
    };
    hold (peakIn_, inP);
    hold (peakOut_, outP);
    hold (peakEr_, erP);
    hold (peakLate_, lateP);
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
    // Version tag for a future migration. No legacy gain path: sessions
    // saved before the wet high-pass / K-weighted trim just load as-is.
    auto state = apvts.copyState();
    state.setProperty ("frrStateVersion", 1, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void FullReflectionReverbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            geometryDirty_.store (true, std::memory_order_release);
            lateDirty_.store (true, std::memory_order_release);
            fdnRoomMean_ = -1.0f;
            if (sampleRate_ > 0.0)
                triggerAsyncUpdate();
        }
}

juce::AudioProcessorEditor* FullReflectionReverbProcessor::createEditor()
{
#if defined (FRR_DSP_BATCH1_TEST)
    return nullptr;
#else
    if constexpr (fr::kProductPlanUi)
        return new PlanEditor (*this);
    else
        return new FullReflectionReverbEditor (*this);
#endif
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FullReflectionReverbProcessor();
}
