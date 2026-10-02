from pathlib import Path
r=Path(__file__).resolve().parents[1]/'Source';p=r/'PluginProcessor.h';s=p.read_text().replace('void adoptSourceMode() noexcept;','void adoptSourceMode(int samples) noexcept;',1);s=s.replace('    bool sourceModeActive() const noexcept','    bool sourceModeResetInProgress() const noexcept { return modeResetActive_; }\n    int sourceModeResetStep() const noexcept { return modeResetStep_; }\n    bool sourceModeActive() const noexcept',1);s=s.replace('    bool sourceModeAudio_ = false, modeFadingOut_ = false;','    bool sourceModeAudio_ = false, modeFadingOut_ = false;\n    bool modeResetActive_ = false, modeResetTarget_ = false;\n    int modeResetStep_ = 0, modeResetBudget_ = 0;',1);p.write_text(s)
p=r/'PluginProcessor.cpp';s=p.read_text();a=s.index('void FullReflectionReverbProcessor::adoptSourceMode()');b=s.index('\nvoid FullReflectionReverbProcessor::adoptStereoGeometry',a)
s=s[:a]+'''void FullReflectionReverbProcessor::adoptSourceMode(int samples) noexcept
{
    const bool target=sourceModePublished_.load(std::memory_order_acquire) && getTotalNumOutputChannels()==2;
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
    modeWetSm_.setCurrentAndTargetValue(0.f);modeWetSm_.setTargetValue(1.f);
    modeResetActive_=modeFadingOut_=false;modeResetBudget_=0;
    geometryPublicationGate_.clear(std::memory_order_release);
    lateDirty_.store(true,std::memory_order_release);
}
''' +s[b:]
s=s.replace('    modeFadingOut_ = false;','    modeFadingOut_ = false;modeResetActive_=false;modeResetTarget_=sourceModeAudio_;modeResetStep_=modeResetBudget_=0;',1)
s=s.replace('if (!sourceModeAudio_ && bypassTarget >= 0.5f','if (!sourceModeAudio_ && !modeResetActive_ && sourceDryDelayMix_.getCurrentValue()<=0.f && bypassTarget >= 0.5f',1)
s=s.replace('''    adoptSourceMode();
    if (nOut == 2 && (stereoSide_ != nullptr || sourceModeAudio_))
        adoptStereoGeometry();
    else
        (void) ism_.readPublishedMetadata (audioGeometryMetadata_);
    if (lateDirty_.exchange (false))
        applyLateConfig();''','''    adoptSourceMode(n);
    if(!modeResetActive_)
    {
        if (nOut == 2 && (stereoSide_ != nullptr || sourceModeAudio_))adoptStereoGeometry();
        else (void) ism_.readPublishedMetadata (audioGeometryMetadata_);
        if (lateDirty_.exchange (false))applyLateConfig();
    }''',1)
needle='''        if(sourceModeAudio_)
        {
            multiRoom_.process(inL+done'''
replace='''        if(modeResetActive_)
        {
            // Histories are cleared in bounded components while the wet fader
            // is zero. Dry/ramp processing continues; no half-reset DSP runs.
            std::fill_n(earlyL_.data(),m,0.f);std::fill_n(earlyR_.data(),m,0.f);
            std::fill_n(lateL_.data(),m,0.f);std::fill_n(lateR_.data(),m,0.f);
            if(side){std::fill_n(side->earlyL.data(),m,0.f);std::fill_n(side->earlyR.data(),m,0.f);std::fill_n(side->lateL.data(),m,0.f);std::fill_n(side->lateR.data(),m,0.f);}
        }
        else if(sourceModeAudio_)
        {
            multiRoom_.process(inL+done'''
assert needle in s;s=s.replace(needle,replace,1);p.write_text(s)
