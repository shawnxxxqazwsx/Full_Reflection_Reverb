#include "PluginProcessor.h"
#include "Parameters.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

static juce::var snapshot(FullReflectionReverbProcessor& p) {
    auto* obj=new juce::DynamicObject;
    for(auto* g:p.getParameters()) if(auto* a=dynamic_cast<juce::RangedAudioParameter*>(g))
        obj->setProperty(a->getParameterID(),p.apvts.getRawParameterValue(a->getParameterID())->load());
    return juce::var(obj);
}
static double rms(const std::vector<float>& a){double e=0; for(auto v:a)e+=double(v)*v; return std::sqrt(e/std::max(size_t(1),a.size()));}
int main(int argc,char** argv) {try {
    if(argc!=2)throw std::runtime_error("Usage: render_probe scenario.json");
    juce::ScopedJuceInitialiser_GUI init;
    auto s=juce::JSON::parse(juce::File(argv[1]));
    if(!s.isObject())throw std::runtime_error("Invalid scenario JSON");
    const int sr=int(s["sample_rate"]), block=int(s["block_size"]), settle=int(s["settle_frames"]), tail=int(s["tail_frames"]);
    const juce::File inputFile(s["input_path"].toString());
    juce::MemoryBlock bytes;
    if(!inputFile.loadFileAsData(bytes)||bytes.getSize()%(2*sizeof(float)))throw std::runtime_error("Invalid stereo float input");
    const auto* input=static_cast<const float*>(bytes.getData());
    const int inFrames=int(bytes.getSize()/(2*sizeof(float))), total=inFrames+tail;
    if(inFrames!=int(s["input_frames"]))throw std::runtime_error("Input frame count mismatch");
    auto p=std::make_unique<FullReflectionReverbProcessor>(); p->setNonRealtime(true);
    juce::AudioProcessor::BusesLayout layout; layout.inputBuses.add(int(s["input_bus_channels"]) == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());layout.outputBuses.add(juce::AudioChannelSet::stereo());
    if(!p->setBusesLayout(layout))throw std::runtime_error("Stereo rejected");
    auto* meta=new juce::DynamicObject;juce::var metaOwner(meta);meta->setProperty("scenario",s);meta->setProperty("apvts_construction_defaults",snapshot(*p));
    auto pars=s["parameters"];
    if(!pars.isObject())throw std::runtime_error("Missing parameters");
    for(const auto& v:pars.getDynamicObject()->getProperties()){
        auto* a=p->apvts.getParameter(v.name.toString());if(!a)throw std::runtime_error("Unknown parameter: "+v.name.toString().toStdString());
        a->setValueNotifyingHost(a->convertTo0to1(float(v.value)));
    }
    if(bool(s["source_mode"]))
    {
        fr::MultiSourceScene scene;
        if(auto* rows=s["sources"].getArray())for(int i=0;i<std::min(rows->size(),fr::MultiSourceScene::kMaxSources);++i)
        {
            const auto row=(*rows)[i];auto& x=scene.sources[(size_t)i];x.id=(uint32_t)int(row["id"]);x.enabled=bool(row["enabled"]);
            x.position={float(row["x"]),float(row["y"]),float(row["z"])};x.gain=float(row["gain"]);x.routeL=float(row["routeL"]);x.routeR=float(row["routeR"]);
        }
        p->setSourceScene(scene,true,false);
    }
    p->prepareToPlay(sr,block);juce::MidiBuffer midi;juce::AudioBuffer<float> buf(2,block);
    for(int pos=0;pos<settle;){int n=std::min(block,settle-pos);buf.setSize(2,n,false,false,true);buf.clear();p->processBlock(buf,midi);pos+=n;}
    meta->setProperty("apvts_after_settle",snapshot(*p));
    meta->setProperty("source_mode_active",p->sourceModeActive());meta->setProperty("reported_latency_samples",p->getLatencySamples());
    meta->setProperty("receiver_geometry_generation",(juce::int64)p->sourceReceiverGeneration());
    const auto& sm=p->sourceAudioMetadata();meta->setProperty("source_geometry_generation",(juce::int64)sm.generation);meta->setProperty("active_source_count",sm.activeSources);
    const double mu=sm.totalReflectedWeight>1e-20?sm.weightedDirX2/sm.totalReflectedWeight:1./3.;meta->setProperty("angular_moment",mu);meta->setProperty("receiver_beta",fr::ReceiverField::betaFromAngularMoment(mu));
    juce::Array<juce::var> rows;for(const auto& x:p->sourceScene().sources){auto* o=new juce::DynamicObject;o->setProperty("id",(juce::int64)x.id);o->setProperty("enabled",x.enabled);o->setProperty("x",x.position.x);o->setProperty("y",x.position.y);o->setProperty("z",x.position.z);o->setProperty("gain",x.gain);o->setProperty("routeL",x.routeL);o->setProperty("routeR",x.routeR);rows.add(juce::var(o));}meta->setProperty("actual_source_scene",rows);
    const auto& f=p->lateFdnConfig();auto* fm=new juce::DynamicObject;
#define CFG(k) fm->setProperty(#k,f.k)
    CFG(sampleRate);CFG(rt60);CFG(hfDamping);CFG(predelaySeconds);CFG(handoffSeconds);CFG(handoffGain);CFG(handoffBandEnergy);CFG(handoffFadeSeconds);CFG(roomMean);CFG(modulation);CFG(lateWidth);CFG(ceilingColor);CFG(t60HiRatio);CFG(t60LoRatio);CFG(materialT60HiRatio);CFG(materialT60LoRatio);CFG(takeoverSeconds);CFG(velvet);
#undef CFG
    meta->setProperty("fdn_config",juce::var(fm));
    auto val=[&](const char* id){return p->apvts.getRawParameterValue(id)->load();};
    auto* gm=new juce::DynamicObject;const float room=(val(IDs::roomWidth)+val(IDs::roomDepth)+val(IDs::roomHeight))/3.f;
    gm->setProperty("wet_setting_gain",fr::wetSettingGain(fr::WetTrimBus::stereo,val(IDs::rt60),val(IDs::earlyLateMix),val(IDs::scatter),val(IDs::hfDamping),room));
    gm->setProperty("wet_loudness_trim",fr::wetLoudnessTrim(fr::WetTrimBus::stereo));
    gm->setProperty("stereo_output_wet_calibration",p->sourceModeActive()?1.f:fr::kStereoOutputWetCalibration);
    gm->setProperty("early_wet_gain",fr::earlyWetGain(val(IDs::scatter)));
    gm->setProperty("dry_wet_constant_power",fr::dryWetConstantPower(val(IDs::dryWet)));
    gm->setProperty("output_gain",fr::dbToGain(val(IDs::outputGain)));
    gm->setProperty("early_level_gain",fr::dbToGain(val(IDs::earlyLevel)));gm->setProperty("late_level_gain",fr::dbToGain(val(IDs::lateLevel)));
    meta->setProperty("output_gain_factors",juce::var(gm));
    std::vector<float> out(size_t(total)*2),mono(inFrames);double peak=0;
    for(int i=0;i<inFrames;++i)mono[i]=0.5f*(input[2*i]+input[2*i+1]);
    for(int pos=0;pos<total;){const int n=std::min(block,total-pos);buf.setSize(2,n,false,false,true);
        for(int c=0;c<2;++c)for(int i=0;i<n;++i)buf.setSample(c,i,pos+i<inFrames?input[2*(pos+i)+c]:0.f);
        p->processBlock(buf,midi);
        for(int c=0;c<2;++c)for(int i=0;i<n;++i){float v=buf.getSample(c,i);if(!std::isfinite(v))throw std::runtime_error("Non-finite output");out[2*(pos+i)+c]=v;peak=std::max(peak,std::abs(double(v)));}pos+=n;
    }
    p->releaseResources();meta->setProperty("output_peak",peak);meta->setProperty("output_rms_all_samples",rms(out));meta->setProperty("input_mid_rms_for_analysis_only",rms(mono));meta->setProperty("reset_protocol","fresh processor, setNonRealtime(true), APVTS overrides before prepareToPlay, then exact silent settle; no reset after settle");
    auto write=[&](const char* field,const std::vector<float>& data){std::ofstream o(s[field].toString().toStdString(),std::ios::binary);o.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()*sizeof(float)));if(!o)throw std::runtime_error(std::string("Write failed: ")+field);};
    write("output_path",out);write("mono_drive_path",mono);
    if(!juce::File(s["render_metadata_path"].toString()).replaceWithText(juce::JSON::toString(metaOwner,false)))throw std::runtime_error("Cannot write metadata");
    std::printf("%s peak=%.9g rms=%.9g frames=%d\n",s["id"].toString().toRawUTF8(),peak,rms(out),total);return 0;
} catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
