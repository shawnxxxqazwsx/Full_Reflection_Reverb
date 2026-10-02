from pathlib import Path
root=Path(__file__).parent
p=root/'Source/PluginProcessor.h';s=p.read_text()
s=s.replace('#include "FdnReverb.h"','#include "FdnReverb.h"\n#include "MultiSourceRoom.h"\n#include "ReceiverField.h"')
s=s.replace('private juce::AudioProcessorValueTreeState::Listener','private juce::AudioProcessorValueTreeState::Listener,\n                                            private juce::AsyncUpdater')
s=s.replace('    /** Factory Size preset', '''    /** Source-scene edits are control-thread operations; audio receives an immutable scene. */
    fr::MultiSourceScene sourceScene() const;
    bool sourceSceneEnabled() const noexcept { return sourceModeRequested_.load (std::memory_order_acquire); }
    void setSourceScene (const fr::MultiSourceScene&, bool enabled);
    void createStereoSourcePair (float separationMetres = 1.0f);
    int sourceSceneLatencySamples() const noexcept { return sourceLatency_; }
    const fr::MultiSourceRoom::SceneMetadata& sourceAudioMetadata() const noexcept { return multiRoom_.audioMetadata(); }

    /** Factory Size preset''',1)
s=s.replace('    void parameterChanged (', '    void handleAsyncUpdate() override;\n    void adoptSourceMode() noexcept;\n    void parameterChanged (',1)
s=s.replace('    fr::ImageSourceEngine ism_;', '''    // Legacy and multi-source modes share the SAME real/imag tank storage.
    fr::MultiSourceRoom multiRoom_;
    std::unique_ptr<fr::ReceiverField> receiver_;
    mutable std::mutex sourceSceneMutex_;
    fr::MultiSourceScene sourceScene_ = fr::MultiSourceScene::defaultStereo ({3.f,1.f,1.6f});
    std::atomic<bool> sourceModeRequested_ {false}, sourceModePublished_ {false};
    std::atomic<int> latencyToReport_ {0};
    bool sourceModeAudio_ = false, modeFadingOut_ = false;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeWetSm_, sourceDryDelayMix_;
    int sourceLatency_ = 0, sourceDryWrite_ = 0, sourceDryMask_ = 0;
    std::vector<float> sourceDryL_, sourceDryR_;
    std::array<float,4096> dryAlignedL_ {}, dryAlignedR_ {};
    double receiverBeta_ = 0.0;
    std::uint32_t receiverSceneGeneration_ = 0;

    fr::ImageSourceEngine ism_;''',1)
s=s.replace('    fr::FdnReverb fdn_;','    fr::FdnReverb& fdn_ = multiRoom_.legacyRealTank();',1)
s=s.replace('''        fr::ImageSourceEngine ism;
        fr::FdnReverb fdn;''','''        explicit StereoSideRuntime (fr::FdnReverb& f) : fdn (f) {}
        fr::ImageSourceEngine ism;
        fr::FdnReverb& fdn;''',1)
p.write_text(s)
p=root/'Source/PluginProcessor.cpp';s=p.read_text()
s=s.replace('''    stopGeometryWorker();
    for (auto* param''','''    stopGeometryWorker();
    cancelPendingUpdate();
    for (auto* param''',1)
s=s.replace('stereoSide_ = std::make_unique<StereoSideRuntime>();','stereoSide_ = std::make_unique<StereoSideRuntime> (multiRoom_.legacyImagTank());',1)
s=s.replace('''    ism_.prepare (sampleRate, 1.80f);
    fdn_.prepare (sampleRate);''','''    multiRoom_.prepare (sampleRate);
    receiver_ = std::make_unique<fr::ReceiverField>();
    receiver_->prepare (sampleRate);
    sourceLatency_ = receiver_->latencySamples();
    int dryCapacity = 1;
    while (dryCapacity <= sourceLatency_ + 4096) dryCapacity <<= 1;
    sourceDryL_.assign ((size_t)dryCapacity,0.f); sourceDryR_.assign ((size_t)dryCapacity,0.f);
    sourceDryMask_ = dryCapacity - 1; sourceDryWrite_ = 0;
    sourceModeAudio_ = sourceModeRequested_.load (std::memory_order_acquire) && getTotalNumOutputChannels() == 2;
    sourceModePublished_.store (sourceModeAudio_,std::memory_order_relaxed);
    modeFadingOut_ = false;
    modeWetSm_.reset (sampleRate,.020); modeWetSm_.setCurrentAndTargetValue (1.f);
    sourceDryDelayMix_.reset (sampleRate,.020);
    sourceDryDelayMix_.setCurrentAndTargetValue (sourceModeAudio_ ? 1.f : 0.f);
    latencyToReport_.store (sourceModeAudio_ ? sourceLatency_ : 0,std::memory_order_release);
    setLatencySamples (sourceModeAudio_ ? sourceLatency_ : 0);
    ism_.prepare (sampleRate, 1.80f);''',1)
s=s.replace('        stereoSide_->fdn.prepare (sampleRate);\n','',1)
# Method definitions before readParam.
anchor='float FullReflectionReverbProcessor::readParam (const char* id) const'
methods='''fr::MultiSourceScene FullReflectionReverbProcessor::sourceScene() const
{
    std::lock_guard<std::mutex> lock (sourceSceneMutex_);
    return sourceScene_;
}

void FullReflectionReverbProcessor::setSourceScene (const fr::MultiSourceScene& requested, bool enabled)
{
    auto scene = requested;
    const auto c = currentIsmConfig();
    for (size_t i=0;i<scene.sources.size();++i)
    {
        auto& x=scene.sources[i];
        if (x.id==0) x.id=(uint32_t)i+1;
        for (size_t j=0;j<i;++j) if(scene.sources[j].id==x.id) x.id=(uint32_t)i+1;
        auto finite=[](float v,float fallback){return std::isfinite(v)?v:fallback;};
        x.position.x=fr::clampf(finite(x.position.x,c.src.x),.2f,std::max(.2f,c.lx-.2f));
        x.position.y=fr::clampf(finite(x.position.y,c.src.y),.2f,std::max(.2f,c.ly-.2f));
        x.position.z=fr::clampf(finite(x.position.z,c.src.z),.2f,std::max(.2f,c.lz-.2f));
        (void)fr::planGeo::clampIntoPlan(c.planShape,c.lx,c.ly,x.position.x,x.position.y);
        x.gain=fr::clampf(finite(x.gain,0.f),0.f,4.f);
        x.routeL=fr::clampf(finite(x.routeL,0.f),-1.f,1.f);
        x.routeR=fr::clampf(finite(x.routeR,0.f),-1.f,1.f);
    }
    {std::lock_guard<std::mutex> lock(sourceSceneMutex_);sourceScene_=scene;}
    sourceModeRequested_.store(enabled,std::memory_order_release);
    requestGeometry();
}

void FullReflectionReverbProcessor::createStereoSourcePair (float separationMetres)
{
    const auto c=currentIsmConfig();
    setSourceScene(fr::MultiSourceScene::defaultStereo(c.src,separationMetres),true);
}

void FullReflectionReverbProcessor::handleAsyncUpdate()
{
    // Invoked by the geometry worker, never directly from the audio callback.
    setLatencySamples(latencyToReport_.load(std::memory_order_acquire));
}

'''
assert anchor in s;s=s.replace(anchor,methods+anchor,1)
p.write_text(s)
