from pathlib import Path
r=Path(__file__).parent;p=r/'Source/PluginProcessor.h';s=p.read_text().replace('std::atomic<int> latencyToReport_ {0};','std::atomic<int> latencyToReport_ {0}, latencyReported_ {0};\n    bool sourcePreparing_ = false;');p.write_text(s)
p=r/'Source/PluginProcessor.cpp';s=p.read_text()
s=s.replace('setLatencySamples(latencyToReport_.load(std::memory_order_acquire));','const int latency=latencyToReport_.load(std::memory_order_acquire);\n    setLatencySamples(latency);\n    latencyReported_.store(latency,std::memory_order_release);',1)
start='''    auto built = fr::ImageSourceEngine::buildTaps (currentIsmConfig());'''
replacement='''    const auto common = currentIsmConfig();
    if (sourceModeRequested_.load(std::memory_order_acquire)
        && getTotalNumOutputChannels()==2 && receiver_ != nullptr && receiver_->isPrepared())
    {
        const auto scene=sourceScene();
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
    auto built = fr::ImageSourceEngine::buildTaps (common);'''
assert start in s;s=s.replace(start,replacement,1)
s=s.replace('''    geometryPublicationGate_.clear (std::memory_order_release);
}

void FullReflectionReverbProcessor::adoptStereoGeometry''','''    sourceModePublished_.store(false,std::memory_order_release);
    geometryPublicationGate_.clear (std::memory_order_release);
}

void FullReflectionReverbProcessor::adoptSourceMode() noexcept
{
    const bool target=sourceModePublished_.load(std::memory_order_acquire) && getTotalNumOutputChannels()==2;
    if(target!=sourceModeAudio_)
    {
        if(!modeFadingOut_){modeWetSm_.setTargetValue(0.f);modeFadingOut_=true;}
        if(modeWetSm_.getCurrentValue()>1.0e-6f) return;
        if(geometryPublicationGate_.test_and_set(std::memory_order_acquire)) return;
        // Algorithm switches reuse the same tank pair. No allocation or queue
        // ownership reset here; only signal history is cleared under the gate.
        multiRoom_.reset();
        ism_.reset();smear_.reset();erBlur_.reset();lateDiff_.reset();erPredelay_.reset();
        if(stereoSide_){stereoSide_->ism.reset();stereoSide_->smear.reset();stereoSide_->blur.reset();stereoSide_->lateDiff.reset();stereoSide_->predelay.reset();stereoSide_->wetHp.reset();}
        for(auto& state:wetHpState_)state.reset();
        if(receiver_)receiver_->reset();
        sourceModeAudio_=target;
        if(target){multiRoom_.adoptPendingScene();receiver_->setMaximumGeometryGeneration(multiRoom_.audioMetadata().generation);}
        else{ism_.adoptPendingGeometry();fdn_.adoptPendingGeometry();if(stereoSide_){stereoSide_->ism.adoptPendingGeometry();stereoSide_->fdn.adoptPendingGeometry();}}
        sourceDryDelayMix_.setTargetValue(target?1.f:0.f);
        latencyToReport_.store(target?sourceLatency_:0,std::memory_order_release);
        modeWetSm_.setCurrentAndTargetValue(0.f);modeWetSm_.setTargetValue(1.f);modeFadingOut_=false;
        geometryPublicationGate_.clear(std::memory_order_release);
        lateDirty_.store(true,std::memory_order_release);
    }
    else if(modeFadingOut_){modeWetSm_.setTargetValue(1.f);modeFadingOut_=false;}
}

void FullReflectionReverbProcessor::adoptStereoGeometry''',1)
s=s.replace('''    // Both engines see the same publication before either processes audio.
''','''    if(sourceModeAudio_)
    {
        multiRoom_.adoptPendingScene();
        if(receiver_)receiver_->setMaximumGeometryGeneration(multiRoom_.audioMetadata().generation);
        geometryPublicationGate_.clear(std::memory_order_release);
        return;
    }
    // Both engines see the same publication before either processes audio.
''',1)
s=s.replace('''    // The caller has already obtained the coherent geometry snapshot.''','''    if(sourceModeAudio_)
    {
        auto cfg=currentFdnConfig(0.f,0.f);
        multiRoom_.setConfig(cfg,readParam(IDs::fdnInject));
        return;
    }
    // The caller has already obtained the coherent geometry snapshot.''',1)
s=s.replace('''    stopGeometryWorker();
    geometryPublicationGate_.clear''','''    stopGeometryWorker();
    sourcePreparing_=true;
    geometryPublicationGate_.clear''',1)
s=s.replace('''    setLatencySamples (sourceModeAudio_ ? sourceLatency_ : 0);''','''    setLatencySamples (sourceModeAudio_ ? sourceLatency_ : 0);
    latencyReported_.store(sourceModeAudio_ ? sourceLatency_ : 0,std::memory_order_release);''',1)
s=s.replace('''    (void) ism_.readPublishedMetadata (audioGeometryMetadata_);
    // C1:''','''    (void) ism_.readPublishedMetadata (audioGeometryMetadata_);
    if(sourceModeAudio_){multiRoom_.adoptPendingScene();receiver_->setMaximumGeometryGeneration(multiRoom_.audioMetadata().generation);}
    // C1:''',1)
s=s.replace('''    startGeometryWorker();
}

void FullReflectionReverbProcessor::releaseResources''','''    sourcePreparing_=false;
    startGeometryWorker();
}

void FullReflectionReverbProcessor::releaseResources''',1)
s=s.replace('''    stopGeometryWorker();
    ism_.reset();''','''    stopGeometryWorker();
    multiRoom_.reset();
    if(receiver_)receiver_->reset();
    std::fill(sourceDryL_.begin(),sourceDryL_.end(),0.f);std::fill(sourceDryR_.begin(),sourceDryR_.end(),0.f);sourceDryWrite_=0;
    ism_.reset();''',1)
s=s.replace('if (bypassTarget >= 0.5f && bypassSm_.getCurrentValue() >= 0.999f)','if (!sourceModeAudio_ && bypassTarget >= 0.5f && bypassSm_.getCurrentValue() >= 0.999f)',1)
s=s.replace('''    if (nOut == 2 && stereoSide_ != nullptr)
        adoptStereoGeometry();''','''    adoptSourceMode();
    if (nOut == 2 && (stereoSide_ != nullptr || sourceModeAudio_))
        adoptStereoGeometry();''',1)
s=s.replace('''    auto* side = nOut == 2 ? stereoSide_.get() : nullptr;''','''    auto* side = nOut == 2 && !sourceModeAudio_ ? stereoSide_.get() : nullptr;''',1)
start=s.index('        for (int i = 0; i < m; ++i)',s.index('auto* side = nOut == 2 && !sourceModeAudio_'))
end=s.index('        const float kEarlyTarget = fr::earlyWetGain (scatter);',start)
old=s[start:end]
# Keep legacy byte arithmetic intact inside its branch.
new='''        for(int i=0;i<m;++i)
        {
            sourceDryL_[(size_t)sourceDryWrite_]=inL[done+i];sourceDryR_[(size_t)sourceDryWrite_]=inR[done+i];
            const int j=(sourceDryWrite_-sourceLatency_)&sourceDryMask_;
            const float t=sourceDryDelayMix_.getNextValue();
            dryAlignedL_[(size_t)i]=t==0.f?inL[done+i]:(1.f-t)*inL[done+i]+t*sourceDryL_[(size_t)j];
            dryAlignedR_[(size_t)i]=t==0.f?inR[done+i]:(1.f-t)*inR[done+i]+t*sourceDryR_[(size_t)j];
            sourceDryWrite_=(sourceDryWrite_+1)&sourceDryMask_;
        }
        const float scatter=readParam(IDs::scatter);
        if(sourceModeAudio_)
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
'''+old.replace('        const float scatter = readParam (IDs::scatter);\n','')+'''        }

'''
s=s[:start]+new+s[end:]
s=s.replace('* (nOut == 2 ? fr::kStereoOutputWetCalibration : 1.0f);','* (nOut == 2 && !sourceModeAudio_ ? fr::kStereoOutputWetCalibration : 1.0f);',1)
s=s.replace('''            const float wetScale = wetTrim * sg;''','''            const float wetScale = wetTrim * sg * modeWetSm_.getNextValue();''',1)
s=s.replace('float yL = (inL[done + i] * (1.0f - dw)', 'float yL = (dryAlignedL_[(size_t)i] * (1.0f - dw)',1)
s=s.replace('float yR = (inR[done + i] * (1.0f - dw)', 'float yR = (dryAlignedR_[(size_t)i] * (1.0f - dw)',1)
s=s.replace('yL = inL[done + i] * gOut * b','yL = dryAlignedL_[(size_t)i] * gOut * b',1).replace('yR = inR[done + i] * gOut * b','yR = dryAlignedR_[(size_t)i] * gOut * b',1)
s=s.replace('''    else if (isInList (parameterID, kLateIds, (int) std::size (kLateIds)))
        lateDirty_.store (true, std::memory_order_release);''','''    else if (isInList (parameterID, kLateIds, (int) std::size (kLateIds)))
    {
        lateDirty_.store (true, std::memory_order_release);
        if(parameterID==IDs::lateWidth && sourceModeRequested_.load(std::memory_order_relaxed))requestGeometry();
    }''',1)
s=s.replace('''        std::this_thread::sleep_for (std::chrono::milliseconds (2));''','''        if(latencyReported_.load(std::memory_order_acquire)!=latencyToReport_.load(std::memory_order_acquire))triggerAsyncUpdate();
        std::this_thread::sleep_for (std::chrono::milliseconds (2));''',1)
s=s.replace('''    state.setProperty ("frrStateVersion", 1, nullptr);''','''    state.setProperty ("frrStateVersion", 1, nullptr);
    if(auto old=state.getChildWithName("SourceScene");old.isValid())state.removeChild(old,nullptr);
    juce::ValueTree node("SourceScene");node.setProperty("schema",1,nullptr);node.setProperty("enabled",sourceSceneEnabled(),nullptr);
    for(const auto& x:sourceScene().sources)
    {
        juce::ValueTree row("Source");row.setProperty("id",(juce::int64)x.id,nullptr);row.setProperty("enabled",x.enabled,nullptr);
        row.setProperty("x",x.position.x,nullptr);row.setProperty("y",x.position.y,nullptr);row.setProperty("z",x.position.z,nullptr);
        row.setProperty("gain",x.gain,nullptr);row.setProperty("routeL",x.routeL,nullptr);row.setProperty("routeR",x.routeR,nullptr);node.addChild(row,-1,nullptr);
    }
    state.addChild(node,-1,nullptr);''',1)
s=s.replace('''            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            requestGeometry();''','''            auto loaded=juce::ValueTree::fromXml(*xml);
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
                setSourceScene(scene,(bool)node.getProperty("enabled",false));
            }
            else sourceModeRequested_.store(false,std::memory_order_release);
            requestGeometry();''',1)
p.write_text(s)
