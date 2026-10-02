#include "PluginProcessor.h"

#include <algorithm>
#include <chrono>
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
        IDs::t60Lo, IDs::t60Hi, IDs::fdnInject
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
    stopGeometryWorker();
    cancelPendingUpdate();
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            apvts.removeParameterListener (ranged->getParameterID(), this);
}

namespace
{
    fr::MultiSourceScene projectSourceScene(fr::MultiSourceScene scene,const fr::IsmConfig& c)
    {
        for(auto& x:scene.sources)
        {
            x.position=fr::MultiSourceRoom::projectPosition(x.position,c);
        }
        return scene;
    }
}
fr::MultiSourceScene FullReflectionReverbProcessor::requestedSourceScene() const
{
    std::lock_guard<std::mutex> lock(sourceSceneMutex_);return sourceScene_;
}
fr::MultiSourceScene FullReflectionReverbProcessor::sourceScene() const
{
    return projectSourceScene(requestedSourceScene(),currentIsmConfig());
}

void FullReflectionReverbProcessor::setSourceScene (const fr::MultiSourceScene& requested, bool enabled, bool notifyHost)
{
    auto scene = requested;
    const auto c = currentIsmConfig();
    for (size_t i=0;i<scene.sources.size();++i)
    {
        auto& x=scene.sources[i];
        auto used=[&](uint32_t id){for(size_t j=0;j<i;++j)if(scene.sources[j].id==id)return true;return false;};
        if((x.enabled || x.id!=0) && (x.id==0||used(x.id))){x.id=1;while(used(x.id))++x.id;}
        auto finite=[](float v,float fallback){return std::isfinite(v)?v:fallback;};
        x.position.x=fr::clampf(finite(x.position.x,c.src.x),.2f,23.8f);
        x.position.y=fr::clampf(finite(x.position.y,c.src.y),.2f,23.8f);
        x.position.z=fr::clampf(finite(x.position.z,c.src.z),.2f,13.8f);
        x.gain=fr::clampf(finite(x.gain,0.f),0.f,4.f);
        x.routeL=fr::clampf(finite(x.routeL,0.f),-1.f,1.f);
        x.routeR=fr::clampf(finite(x.routeR,0.f),-1.f,1.f);
    }
    {std::lock_guard<std::mutex> lock(sourceSceneMutex_);sourceScene_=scene;}
    sourceModeRequested_.store(enabled,std::memory_order_release);
    requestGeometry();
    if(notifyHost)updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
}

void FullReflectionReverbProcessor::createStereoSourcePair (float separationMetres)
{
    const auto c=currentIsmConfig();
    setSourceScene(fr::MultiSourceScene::defaultStereo(c.src,separationMetres),true);
}

void FullReflectionReverbProcessor::handleAsyncUpdate()
{
    // Invoked by the geometry worker, never directly from the audio callback.
    const int latency=latencyToReport_.load(std::memory_order_acquire);
    setLatencySamples(latency);
    latencyReported_.store(latency,std::memory_order_release);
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
    c.sampleRate = (float) sampleRate_.load (std::memory_order_relaxed);
    c.includeDirect = false;
    c.earSeparation = 0.175f;
    c.speedOfSound = fr::kSpeedOfSound;
    c.airAbsorption = readParam (IDs::airAbsorption);
    c.rt60 = readParam (IDs::rt60);
    c.immersive = geometryLayout_.load (std::memory_order_acquire);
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
    c.sampleRate = (float) sampleRate_.load (std::memory_order_relaxed);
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
    c.t60HiRatio = readParam (IDs::t60Hi);
    c.t60LoRatio = readParam (IDs::t60Lo);
    c.materialT60HiRatio = fr::meanMaterialT60Hi (mats);
    c.materialT60LoRatio = fr::meanMaterialT60Lo (mats);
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
    // ISM clamps its private geometry copy. Never call host parameter
    // notifications from this worker (or from offline processBlock).

    const auto common = currentIsmConfig();
    if (sourceModeRequested_.load(std::memory_order_acquire)
        && getTotalNumOutputChannels()==2 && receiver_ != nullptr && receiver_->isPrepared())
    {
        const auto scene=projectSourceScene(requestedSourceScene(),common);
        auto builtScene=fr::MultiSourceRoom::buildScene(common,scene);
        auto roomConfig=currentFdnConfig(0.f,0.f);
        const double mu=builtScene->totalReflectedWeight>1e-20
            ? builtScene->weightedDirX2/builtScene->totalReflectedWeight : 1.0/3.0;
        auto target=fr::ReceiverField::buildCoefficients(common.sampleRate,common.earSeparation,
            common.speedOfSound,fr::ComplexFdn::gamma*readParam(IDs::lateWidth),
            fr::ReceiverField::betaFromAngularMoment(mu));
        while(geometryPublicationGate_.test_and_set(std::memory_order_acquire)) std::this_thread::yield();
        const auto generation=multiRoom_.publish(*builtScene,roomConfig);
        target.geometryGeneration=generation;
        if(sourcePreparing_) (void)receiver_->prepare(common.sampleRate,target);
        else (void)receiver_->publish(target);
        receiverBeta_=target.beta;receiverSceneGeneration_=generation;
        sourceModePublished_.store(true,std::memory_order_release);
        geometryPublicationGate_.clear(std::memory_order_release);
        return;
    }
    const auto builtStorage = fr::ImageSourceEngine::buildTapsOnHeap (common);
    const auto& built = *builtStorage;

    auto fdnCfg = currentFdnConfig (built.lateHandoffSeconds, built.lateHandoffGain);
    fdnCfg.takeoverSeconds = built.takeoverSeconds;
    fdnCfg.handoffBandEnergy = built.handoffBandEnergy;
    fdnCfg.handoffFadeSeconds = built.fadeSeconds;
    const bool scaleChanged = std::abs (fdnCfg.roomMean - geometryRoomMean_) > 1.0e-3f
                              || std::abs (fdnCfg.sampleRate - geometryScaleFs_) > 0.5f;
    // Tap construction is outside the publication gate. Only the producer
    // waits; the audio callback uses one non-blocking attempt at block start.
    while (geometryPublicationGate_.test_and_set (std::memory_order_acquire))
        std::this_thread::yield();
    ism_.publish (built);
    if (stereoSide_ != nullptr)
        stereoSide_->ism.publish (built);
    if (scaleChanged)
    {
        fdn_.applyRoomScale (fdnCfg);
        if (stereoSide_ != nullptr)
            stereoSide_->fdn.applyRoomScale (fdnCfg);
        geometryRoomMean_ = fdnCfg.roomMean;
        geometryScaleFs_ = fdnCfg.sampleRate;
    }
    else
    {
        // Src / listener / Shape / Ceiling / β: ISM swap + queued FDN params.
        fdn_.queueConfig (fdnCfg);
        if (stereoSide_ != nullptr)
            stereoSide_->fdn.queueConfig (fdnCfg);
    }
    sourceModePublished_.store(false,std::memory_order_release);
    geometryPublicationGate_.clear (std::memory_order_release);
}

void FullReflectionReverbProcessor::adoptSourceMode(int samples) noexcept
{
    const bool target=sourceModePublished_.load(std::memory_order_acquire) && getTotalNumOutputChannels()==2;
    if(modeResumeNextBlock_){modeResumeNextBlock_=false;modeWetSm_.setTargetValue(1.f);}
    if(!modeResetActive_)
    {
        if(target==sourceModeAudio_)
        {
            if(modeFadingOut_){modeWetSm_.setTargetValue(1.f);modeFadingOut_=false;}
            return;
        }
        if(!modeFadingOut_){modeWetSm_.setTargetValue(0.f);modeFadingOut_=true;}
        if(modeWetSm_.getCurrentValue()>1.0e-6f)return;
        modeResetActive_=true;modeResetTarget_=target;modeResetStep_=0;modeResetBudget_=0;
    }
    else if(target!=modeResetTarget_)
    {
        // A rapid reversal still completes a clean destination reset. Never
        // resume a half-cleared tank or resurrect an inactive mode's history.
        modeResetTarget_=target;modeResetStep_=0;modeResetBudget_=0;
    }
    modeResetBudget_=std::min(512,modeResetBudget_+std::max(0,samples));
    while(modeResetBudget_>=64 && modeResetStep_<8)
    {
        if(geometryPublicationGate_.test_and_set(std::memory_order_acquire))return;
        const int step=modeResetStep_;
        if(step==0)multiRoom_.legacyRealTank().resetStereoOnly();
        else if(step==1)multiRoom_.legacyImagTank().resetStereoOnly();
        else if(step>=2&&step<=5)
        {
            if(modeResetTarget_)multiRoom_.resetSourceHistory(step-2);
            else if(step==2)ism_.reset();
            else if(step==3){if(stereoSide_)stereoSide_->ism.reset();}
            else if(step==4){smear_.reset();erBlur_.reset();}
            else if(stereoSide_){stereoSide_->smear.reset();stereoSide_->blur.reset();stereoSide_->lateDiff.reset();stereoSide_->predelay.reset();stereoSide_->wetHp.reset();}
        }
        else if(step==6)
        {
            lateDiff_.reset();erPredelay_.reset();for(auto& state:wetHpState_)state.reset();
            multiRoom_.clearSourceTransitionHold();
        }
        else if(modeResetTarget_&&receiver_)receiver_->reset();
        ++modeResetStep_;modeResetBudget_-=64;
        geometryPublicationGate_.clear(std::memory_order_release);
    }
    if(modeResetStep_<8)return;
    if(geometryPublicationGate_.test_and_set(std::memory_order_acquire))return;
    sourceModeAudio_=modeResetTarget_;
    if(sourceModeAudio_){multiRoom_.adoptPendingScene();receiver_->setMaximumGeometryGeneration(multiRoom_.audioMetadata().generation);}
    else{ism_.adoptPendingGeometry();fdn_.adoptPendingGeometry();if(stereoSide_){stereoSide_->ism.adoptPendingGeometry();stereoSide_->fdn.adoptPendingGeometry();}}
    sourceDryDelayMix_.setTargetValue(sourceModeAudio_?1.f:0.f);
    latencyToReport_.store(sourceModeAudio_?sourceLatency_:0,std::memory_order_release);
    modeWetSm_.setCurrentAndTargetValue(0.f);
    modeResetActive_=modeFadingOut_=false;modeResumeNextBlock_=true;modeResetBudget_=0;
    geometryPublicationGate_.clear(std::memory_order_release);
    lateDirty_.store(true,std::memory_order_release);
}

void FullReflectionReverbProcessor::adoptStereoGeometry() noexcept
{
    if (geometryPublicationGate_.test_and_set (std::memory_order_acquire))
        return;
    if(sourceModeAudio_)
    {
        multiRoom_.adoptPendingScene();
        if(receiver_)receiver_->setMaximumGeometryGeneration(multiRoom_.audioMetadata().generation);
        geometryPublicationGate_.clear(std::memory_order_release);
        return;
    }
    // Both engines see the same publication before either processes audio.
    // This transfers bank ownership, never copies a tap bank or allocates.
    ism_.adoptPendingGeometry();
    fdn_.adoptPendingGeometry();
    if (stereoSide_ != nullptr)
    {
        stereoSide_->ism.adoptPendingGeometry();
        stereoSide_->fdn.adoptPendingGeometry();
    }
    (void) ism_.readPublishedMetadata (audioGeometryMetadata_);
    geometryPublicationGate_.clear (std::memory_order_release);
}

void FullReflectionReverbProcessor::applyLateConfig() noexcept
{
    if(sourceModeAudio_)
    {
        auto cfg=currentFdnConfig(0.f,0.f);
        multiRoom_.setConfig(cfg,readParam(IDs::fdnInject));
        return;
    }
    // The caller has already obtained the coherent geometry snapshot. Reading
    // it again here could race the paired stereo publication boundary.
    const float fade0 = audioGeometryMetadata_.lateHandoffSeconds;
    const float tMix = fade0 + 0.5f * audioGeometryMetadata_.fadeSeconds;
    const float gain = fr::handoffGainFromEdr (tMix, audioGeometryMetadata_.handoffBandEnergy,
                                              readParam (IDs::rt60));
    auto fdnCfg = currentFdnConfig (fade0, gain);
    fdnCfg.takeoverSeconds = audioGeometryMetadata_.takeoverSeconds;
    fdnCfg.handoffBandEnergy = audioGeometryMetadata_.handoffBandEnergy;
    fdnCfg.handoffFadeSeconds = audioGeometryMetadata_.fadeSeconds;
    fdn_.setConfig (fdnCfg); // no allocation — safe on the audio thread
    if (stereoSide_ != nullptr)
        stereoSide_->fdn.setConfig (fdnCfg);
}

void FullReflectionReverbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    stopGeometryWorker();
    sourcePreparing_=true;
    geometryPublicationGate_.clear (std::memory_order_relaxed);
    geometryRoomMean_ = geometryScaleFs_ = -1.0f;
    sampleRate_.store ((float) sampleRate, std::memory_order_release);
    maxBlock_ = juce::jmax (samplesPerBlock, 32);

    audioGeometryMetadata_ = {};
    // Extra audio state belongs only to stereo-input/stereo-output. Allocation
    // and preparation finish before the callback/geometry worker can run.
    if (getTotalNumOutputChannels() == 2 && getTotalNumInputChannels() > 1)
        stereoSide_ = std::make_unique<StereoSideRuntime> (multiRoom_.legacyImagTank());
    else
        stereoSide_.reset();
    multiRoom_.prepare (sampleRate);
    receiver_ = std::make_unique<fr::ReceiverField>();
    receiver_->prepare (sampleRate);
    sourceLatency_ = receiver_->latencySamples();
    int dryCapacity = 1;
    while (dryCapacity <= sourceLatency_ + 4096) dryCapacity <<= 1;
    sourceDryL_.assign ((size_t)dryCapacity,0.f); sourceDryR_.assign ((size_t)dryCapacity,0.f);
    sourceDryMask_ = dryCapacity - 1; sourceDryWrite_ = 0;
    sourceModeAudio_ = sourceModeRequested_.load (std::memory_order_acquire) && getTotalNumOutputChannels() == 2;
    sourceModePublished_.store (sourceModeAudio_,std::memory_order_relaxed);
    modeFadingOut_ = false;modeResetActive_=false;modeResumeNextBlock_=false;modeResetTarget_=sourceModeAudio_;modeResetStep_=modeResetBudget_=0;
    modeWetSm_.reset (sampleRate,.020); modeWetSm_.setCurrentAndTargetValue (1.f);
    sourceDryDelayMix_.reset (sampleRate,.020);
    sourceDryDelayMix_.setCurrentAndTargetValue (sourceModeAudio_ ? 1.f : 0.f);
    latencyToReport_.store (sourceModeAudio_ ? sourceLatency_ : 0,std::memory_order_release);
    setLatencySamples (sourceModeAudio_ ? sourceLatency_ : 0);
    latencyReported_.store(sourceModeAudio_ ? sourceLatency_ : 0,std::memory_order_release);
    ism_.prepare (sampleRate, 1.80f);
    smear_.prepare (sampleRate);
    erBlur_.prepare (sampleRate);
    lateDiff_.prepare (sampleRate);
    bedDiff_.prepare (sampleRate);
    if (stereoSide_ != nullptr)
    {
        stereoSide_->ism.prepare (sampleRate, 1.80f);
        stereoSide_->smear.prepare (sampleRate);
        stereoSide_->blur.prepare (sampleRate);
        stereoSide_->lateDiff.prepare (sampleRate);
        stereoSide_->wetHp.reset();
        stereoSide_->predelay.prepare (sampleRate);
    }
    applyImmersiveRouting();
    const auto preparedGeneration = geometryRequested_.load (std::memory_order_acquire);
    rebuildEarly();
    geometryCompleted_.store (preparedGeneration, std::memory_order_release);
    (void) ism_.readPublishedMetadata (audioGeometryMetadata_);
    if(sourceModeAudio_){multiRoom_.adoptPendingScene();receiver_->setMaximumGeometryGeneration(multiRoom_.audioMetadata().generation);}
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
    injSm_ = audioGeometryMetadata_.injectScale * readParam (IDs::fdnInject);
    erPredelay_.prepare (sampleRate);
    wetHp_.setSampleRate (sampleRate);
    for (auto& s : wetHpState_)
        s.reset();

    lateDirty_.store (false);
    geometryOffline_.store (isNonRealtime(), std::memory_order_release);
    sourcePreparing_=false;
    startGeometryWorker();
}

void FullReflectionReverbProcessor::releaseResources()
{
    stopGeometryWorker();
    multiRoom_.reset();
    if(receiver_)receiver_->reset();
    std::fill(sourceDryL_.begin(),sourceDryL_.end(),0.f);std::fill(sourceDryR_.begin(),sourceDryR_.end(),0.f);sourceDryWrite_=0;
    ism_.reset();
    fdn_.reset();
    erPredelay_.reset();
    smear_.reset();
    erBlur_.reset();
    lateDiff_.reset();
    bedDiff_.reset();
    if (stereoSide_ != nullptr)
    {
        stereoSide_->ism.reset();
        stereoSide_->fdn.reset();
        stereoSide_->smear.reset();
        stereoSide_->blur.reset();
        stereoSide_->lateDiff.reset();
        stereoSide_->wetHp.reset();
        stereoSide_->predelay.reset();
    }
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
    geometryLayout_.store (immersiveKind_, std::memory_order_release);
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
        fdn_.setSurroundDecode (w, 16, layout.lfeIndex);
        fillHostMap (layout, out, hostMap_);
    }
    else if (immersiveKind_ == fr::ImmersiveLayout::auro131)
    {
        float w[14 * fr::FdnReverb::kLines];
        fr::fillFdnDecodeAuro131 (w);
        fdn_.setSurroundDecode (w, 14, layout.lfeIndex);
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
    requestGeometry();
}

void FullReflectionReverbProcessor::processorLayoutsChanged()
{
    applyImmersiveRouting();
    requestGeometry();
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
        const float injTarget = audioGeometryMetadata_.injectScale * readParam (IDs::fdnInject);
        const float wetS = audioGeometryMetadata_.scatteredEnergy > 1.0e-10f ? 1.0f : 0.0f;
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
    if (!sourceModeAudio_ && !modeResetActive_ && !modeResumeNextBlock_ && sourceDryDelayMix_.getCurrentValue()<=0.f && bypassTarget >= 0.5f && bypassSm_.getCurrentValue() >= 0.999f)
    {
        processBypass (buffer, n, nIn, nOut);
        return;
    }

    const bool offline = isNonRealtime();
    geometryOffline_.store (offline, std::memory_order_release);
    if (offline)
        serviceGeometry(); // deterministic next-block rebuild; never the RT path
    adoptSourceMode(n);
    if(!modeResetActive_ && !modeResumeNextBlock_)
    {
        if (nOut == 2 && (stereoSide_ != nullptr || sourceModeAudio_))adoptStereoGeometry();
        else (void) ism_.readPublishedMetadata (audioGeometryMetadata_);
        if (lateDirty_.exchange (false))applyLateConfig();
    }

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
    auto* side = nOut == 2 && !sourceModeAudio_ ? stereoSide_.get() : nullptr;

    int done = 0;
    while (done < n)
    {
        const int m = juce::jmin (chunk, n - done);

        for(int i=0;i<m;++i)
        {
            sourceDryL_[(size_t)sourceDryWrite_]=inL[done+i];sourceDryR_[(size_t)sourceDryWrite_]=inR[done+i];
            const int j=(sourceDryWrite_-sourceLatency_)&sourceDryMask_;
            const float t=sourceDryDelayMix_.getNextValue();
            dryAlignedL_[(size_t)i]=t==0.f?inL[done+i]:(1.f-t)*inL[done+i]+t*sourceDryL_[(size_t)j];
            dryAlignedR_[(size_t)i]=t==0.f?inR[done+i]:(1.f-t)*inR[done+i]+t*sourceDryR_[(size_t)j];
            sourceDryWrite_=(sourceDryWrite_+1)&sourceDryMask_;
        }
        const float scatter=readParam(IDs::scatter);
        if(modeResetActive_ || modeResumeNextBlock_)
        {
            // Histories are cleared in bounded components while the wet fader
            // is zero. Dry/ramp processing continues; no half-reset DSP runs.
            std::fill_n(earlyL_.data(),m,0.f);std::fill_n(earlyR_.data(),m,0.f);
            std::fill_n(lateL_.data(),m,0.f);std::fill_n(lateR_.data(),m,0.f);
            if(side){std::fill_n(side->earlyL.data(),m,0.f);std::fill_n(side->earlyR.data(),m,0.f);std::fill_n(side->lateL.data(),m,0.f);std::fill_n(side->lateR.data(),m,0.f);}
        }
        else if(sourceModeAudio_)
        {
            multiRoom_.process(inL+done,inR+done,earlyL_.data(),earlyR_.data(),lateL_.data(),lateR_.data(),m,false);
            lateDiff_.process(lateL_.data(),lateR_.data(),m);
            receiver_->processLate(lateL_.data(),lateR_.data(),m);
            receiver_->processEarly(earlyL_.data(),earlyR_.data(),m,fr::erImageBlurAmount(scatter));
            float* erCh[2]={earlyL_.data(),earlyR_.data()};
            erPredelay_.process(erCh,2,m,readParam(IDs::preDelay)*.001f);
        }
        else
        {
        for (int i = 0; i < m; ++i)
        {
            inScratch_[(size_t) i] = 0.5f * (inL[done + i] + inR[done + i]);
            if (side != nullptr)
                side->input[(size_t) i] = 0.5f * (inL[done + i] - inR[done + i]);
        }

        ism_.process (inScratch_.data(), specL_.data(), specR_.data(),
                      diffL_.data(), diffR_.data(), lastL_.data(), lastR_.data(), m,
                      earlyL_.data(), earlyR_.data(), side == nullptr);
        if (side != nullptr)
            side->ism.process (side->input.data(), side->specL.data(), side->specR.data(),
                               side->diffL.data(), side->diffR.data(),
                               side->lastL.data(), side->lastR.data(), m,
                               side->earlyL.data(), side->earlyR.data(), false);
        const float injTarget = audioGeometryMetadata_.injectScale * readParam (IDs::fdnInject);
        const float wetS = audioGeometryMetadata_.scatteredEnergy > 1.0e-10f ? 1.0f : 0.0f;
        smear_.process (diffL_.data(), diffR_.data(), m, wetS);
        if (side != nullptr)
            side->smear.process (side->diffL.data(), side->diffR.data(), m, wetS);
        for (int i = 0; i < m; ++i)
        {
            injSm_ += audioSmooth_ * (injTarget - injSm_);
            inScratch_[(size_t) i] += injSm_ * 0.5f
                * (specL_[(size_t) i] + specR_[(size_t) i]
                   + diffL_[(size_t) i] + diffR_[(size_t) i]
                   + lastL_[(size_t) i] + lastR_[(size_t) i]);
            if (side != nullptr)
                side->input[(size_t) i] += injSm_ * 0.5f
                    * (side->specL[(size_t) i] + side->specR[(size_t) i]
                       + side->diffL[(size_t) i] + side->diffR[(size_t) i]
                       + side->lastL[(size_t) i] + side->lastR[(size_t) i]);
        }
        fdn_.process (inScratch_.data(), lateL_.data(), lateR_.data(), m, side == nullptr);
        if (side != nullptr)
        {
            // Scalar Mid readout of a fully reverberated Side history. Its
            // odd decode uses the tank's own per-sample Late Width smoother.
            side->fdn.processMidToSide (side->input.data(), side->lateL.data(),
                                        side->lateR.data(), m, false);
            // Keep this odd signal in independent copies of the same Side
            // allpass history. Mixing first would turn finite-precision
            // filter state into a source of spurious Mid content.
            side->lateDiff.process (side->lateL.data(), side->lateR.data(), m);
        }
        // Independent Mid/Side allpasses. Surround / HOA keep the tank decode.
        lateDiff_.process (lateL_.data(), lateR_.data(), m);

        // Blur the listening ER only. The inject sum above used the
        // coherent image so the 0.16 feed stays the documented one.
        const float erBlurAmount = fr::erImageBlurAmount (scatter);
        const float erDelaySeconds = readParam (IDs::preDelay) * 0.001f;
        erBlur_.process (earlyL_.data(), earlyR_.data(), m,
                         erBlurAmount);
        {
            float* erCh[2] = { earlyL_.data(), earlyR_.data() };
            erPredelay_.process (erCh, 2, m, erDelaySeconds);
        }
        if (side != nullptr)
        {
            // One geometric source, two independent signal histories. Blur
            // both ears before taking this history's mean so the increment
            // remains exactly odd and contributes no new mono fold content.
            side->blur.process (side->earlyL.data(), side->earlyR.data(), m,
                                erBlurAmount);
            float* erCh[2] = { side->earlyL.data(), side->earlyR.data() };
            side->predelay.process (erCh, 2, m, erDelaySeconds);
        }

        }

        const float kEarlyTarget = fr::earlyWetGain (scatter);
        const float wetTrim = fr::wetLoudnessTrim (fr::WetTrimBus::stereo)
                            * (nOut == 2 && !sourceModeAudio_ ? fr::kStereoOutputWetCalibration : 1.0f);
        float pIn = 0.0f, pOut = 0.0f, pEr = 0.0f, pLate = 0.0f;
        for (int i = 0; i < m; ++i)
        {
            const float dw = dryWetSm_.getNextValue();
            const float mix = mixSm_.getNextValue();
            const float gOut = gainSm_.getNextValue();
            const float g = gOut * fr::dryWetConstantPower (dw);
            const float sg = settingSm_.getNextValue();
            const float wetScale = wetTrim * sg * modeWetSm_.getNextValue();
            const float b = bypassSm_.getNextValue();
            kEarlySm_ += audioSmooth_ * (kEarlyTarget - kEarlySm_);
            const float kEarly = kEarlySm_;
            const float erL = fr::finiteOrZero (earlyL_[(size_t) i]);
            const float erR = fr::finiteOrZero (earlyR_[(size_t) i]);
            const float ltL = fr::finiteOrZero (lateL_[(size_t) i]);
            const float ltR = fr::finiteOrZero (lateR_[(size_t) i]);
            const float erS = side != nullptr ? fr::finiteOrZero (0.5f
                * (side->earlyL[(size_t) i] + side->earlyR[(size_t) i])) : 0.0f;
            const float ltS = side != nullptr ? fr::finiteOrZero (side->lateL[(size_t) i]) : 0.0f;
            const float eG = earlySm_.getNextValue();
            const float lG = lateSm_.getNextValue();
            const float sumL = (1.0f - mix) * erL * kEarly * eG + mix * ltL * lG;
            const float sumR = (1.0f - mix) * erR * kEarly * eG + mix * ltR * lG;
            const float wetL = fr::finiteOrZero (wetHp_.tick (wetHpState_[0], sumL) * wetScale);
            const float wetR = fr::finiteOrZero (wetHp_.tick (wetHpState_[1], sumR) * wetScale);
            const float sumS = (1.0f - mix) * erS * kEarly * eG + mix * ltS * lG;
            const float wetS = side != nullptr
                ? fr::finiteOrZero (wetHp_.tick (side->wetHp, sumS) * wetScale) : 0.0f;
            // One scalar high-pass preserves the odd response exactly up to
            // final output addition. The existing mono filters are untouched.
            float yL = (dryAlignedL_[(size_t)i] * (1.0f - dw) + (wetL + wetS) * dw) * g;
            float yR = (dryAlignedR_[(size_t)i] * (1.0f - dw) + (wetR - wetS) * dw) * g;
            if (b > 1.0e-6f)
            {
                yL = dryAlignedL_[(size_t)i] * gOut * b + yL * (1.0f - b);
                yR = dryAlignedR_[(size_t)i] * gOut * b + yR * (1.0f - b);
            }
            outL[done + i] = yL;
            outR[done + i] = yR;
            pIn = std::max (pIn, std::max (std::abs (inL[done + i]), std::abs (inR[done + i])));
            pEr = std::max (pEr, std::max (std::abs ((erL + erS) * kEarly * wetScale),
                                           std::abs ((erR - erS) * kEarly * wetScale)));
            pLate = std::max (pLate, std::max (std::abs ((ltL + ltS) * wetScale),
                                               std::abs ((ltR - ltS) * wetScale)));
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
        requestGeometry();
    else if (isInList (parameterID, kLateIds, (int) std::size (kLateIds)))
    {
        lateDirty_.store (true, std::memory_order_release);
        if(parameterID==IDs::lateWidth && sourceModeRequested_.load(std::memory_order_relaxed))requestGeometry();
    }
}

void FullReflectionReverbProcessor::requestGeometry() noexcept
{
    geometryRequested_.fetch_add (1, std::memory_order_release);
}

void FullReflectionReverbProcessor::startGeometryWorker()
{
    geometryStop_.store (false, std::memory_order_release);
    geometryWorker_ = std::thread ([this] { geometryWorkerLoop(); });
}

void FullReflectionReverbProcessor::stopGeometryWorker() noexcept
{
    geometryStop_.store (true, std::memory_order_release);
    if (geometryWorker_.joinable())
        geometryWorker_.join();
}

void FullReflectionReverbProcessor::serviceGeometry()
{
    if (geometryCompleted_.load (std::memory_order_acquire)
        == geometryRequested_.load (std::memory_order_acquire))
        return;
    // Single publisher, even if the host changes non-realtime mode while a
    // worker build is in flight. Real-time processBlock never calls here.
    std::lock_guard<std::mutex> lock (geometryBuildMutex_);
    const auto requested = geometryRequested_.load (std::memory_order_acquire);
    if (geometryCompleted_.load (std::memory_order_relaxed) == requested)
        return;
    rebuildEarly();
    geometryCompleted_.store (requested, std::memory_order_release);
}

void FullReflectionReverbProcessor::geometryWorkerLoop()
{
    while (! geometryStop_.load (std::memory_order_acquire))
    {
        if (! geometryOffline_.load (std::memory_order_acquire))
            serviceGeometry();
        if(latencyReported_.load(std::memory_order_acquire)!=latencyToReport_.load(std::memory_order_acquire))triggerAsyncUpdate();
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
}

double FullReflectionReverbProcessor::getTailLengthSeconds() const
{
    // Read atomic host parameters, never live audio-owned FDN state. The
    // longest shelf endpoint is relevant even when HF damping shortens the
    // air band. Include material multipliers and a 90 dB decay allowance
    // (1.5 T60), then conservative geometry/diffuser delay plus predelay.
    const auto c = currentFdnConfig (0.0f, 0.0f);
    const float lo = fr::lateT60KnobBand (c.rt60, c.t60LoRatio * c.materialT60LoRatio);
    const float hi = fr::lateT60KnobBand (c.rt60, c.t60HiRatio * c.materialT60HiRatio);
    const double longestT60 = (double) std::max (lo, hi);
    return 1.80 + 0.25 + (double) fr::clampf (c.predelaySeconds, 0.0f, 0.1f)
           + 1.5 * longestT60;
}

void FullReflectionReverbProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Version tag for a future migration. No legacy gain path: sessions
    // saved before the wet high-pass / K-weighted trim just load as-is.
    auto state = apvts.copyState();
    state.setProperty ("frrStateVersion", 1, nullptr);
    if(auto old=state.getChildWithName("SourceScene");old.isValid())state.removeChild(old,nullptr);
    juce::ValueTree node("SourceScene");node.setProperty("schema",1,nullptr);node.setProperty("enabled",sourceSceneEnabled(),nullptr);
    for(const auto& x:requestedSourceScene().sources)
    {
        juce::ValueTree row("Source");row.setProperty("id",(juce::int64)x.id,nullptr);row.setProperty("enabled",x.enabled,nullptr);
        row.setProperty("x",x.position.x,nullptr);row.setProperty("y",x.position.y,nullptr);row.setProperty("z",x.position.z,nullptr);
        row.setProperty("gain",x.gain,nullptr);row.setProperty("routeL",x.routeL,nullptr);row.setProperty("routeR",x.routeR,nullptr);node.addChild(row,-1,nullptr);
    }
    state.addChild(node,-1,nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void FullReflectionReverbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto loaded=juce::ValueTree::fromXml(*xml);
            apvts.replaceState(loaded);
            auto node=loaded.getChildWithName("SourceScene");
            if(node.isValid() && (int)node.getProperty("schema",0)==1)
            {
                fr::MultiSourceScene scene;
                for(int i=0;i<std::min(node.getNumChildren(),fr::MultiSourceScene::kMaxSources);++i)
                {
                    const auto row=node.getChild(i);auto& x=scene.sources[(size_t)i];
                    x.id=(uint32_t)(juce::int64)row.getProperty("id",i+1);x.enabled=(bool)row.getProperty("enabled",false);
                    x.position={(float)row.getProperty("x",3.f),(float)row.getProperty("y",1.f),(float)row.getProperty("z",1.6f)};
                    x.gain=(float)row.getProperty("gain",.5f);x.routeL=(float)row.getProperty("routeL",1.f);x.routeR=(float)row.getProperty("routeR",0.f);
                }
                setSourceScene(scene,(bool)node.getProperty("enabled",false),false);
            }
            else sourceModeRequested_.store(false,std::memory_order_release);
            requestGeometry();
            lateDirty_.store (true, std::memory_order_release);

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
