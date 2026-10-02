#pragma once
#include "PluginProcessor.h"

/** Control-thread scene editor. Existing APVTS IDs remain unchanged; the scene
    is stored in the versioned SourceScene child of processor state. */
class SourceScenePanel final : public juce::Component, private juce::Timer
{
public:
    explicit SourceScenePanel(FullReflectionReverbProcessor& p):processor(p)
    {
        addAndMakeVisible(useSources);useSources.setButtonText("Physical point sources (stereo output)");
        useSources.onClick=[this]{commit();};
        addAndMakeVisible(stereoPair);stereoPair.setButtonText("Stereo pair: 1 m");
        stereoPair.onClick=[this]{processor.createStereoSourcePair(1.f);refresh();};
        addAndMakeVisible(addSource);addSource.setButtonText("Add source");
        addSource.onClick=[this]{auto s=processor.requestedSourceScene();for(size_t i=0;i<s.sources.size();++i)if(!s.sources[i].enabled){auto& x=s.sources[i];x.id=x.id?x.id:(uint32_t)i+1;x.enabled=true;x.position={value(IDs::srcX),value(IDs::srcY),value(IDs::srcZ)};x.gain=.5f;x.routeL=1.f;x.routeR=0.f;processor.setSourceScene(s,true);break;}refresh();};
        for(int i=0;i<4;++i)
        {
            auto& row=rows[(size_t)i];addAndMakeVisible(row.enabled);row.enabled.setButtonText("S"+juce::String(i+1));row.enabled.onClick=[this]{commit();};
            for(auto* slider:{&row.x,&row.y,&row.z,&row.gain,&row.left,&row.right})
            {
                addAndMakeVisible(*slider);slider->setSliderStyle(juce::Slider::LinearHorizontal);
                slider->setTextBoxStyle(juce::Slider::TextBoxBelow,false,76,20);slider->setNumDecimalPlacesToDisplay(2);
                slider->onValueChange=[this]{if(!loading)commit();};
            }
            row.gain.setRange(-60,12,.01);row.gain.setTextValueSuffix(" dB");
            row.left.setRange(-1,1,.01);row.right.setRange(-1,1,.01);
            for(auto* slider:{&row.x,&row.y,&row.z})slider->setTextValueSuffix(" m");
        }
        setSize(840,400);refresh();startTimerHz(5);
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff17202d));g.setColour(juce::Colours::white);g.setFont(15.f);
        const char* labels[]={"Enabled","X","Y","Height Z","Source gain","L input weight","R input weight"};
        const int xs[]={18,100,210,320,430,560,690};const int widths[]={75,100,100,100,120,120,120};
        for(int i=0;i<7;++i)g.drawText(labels[i],xs[i],63,widths[i],24,juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xffacb8c9));g.setFont(13.f);
        g.drawFittedText("Each source uses gain * (L weight * input L + R weight * input R). Positions are metres from the room origin.",18,324,805,30,juce::Justification::centredLeft,2);
        g.drawFittedText("Four point sources share one room tail. Stereo preset: L/R at half gain each. Mode changes fade/reset the tail; scenes are saved with the session.",18,356,805,32,juce::Justification::centredLeft,2);
    }
    void resized() override
    {
        useSources.setBounds(18,16,390,30);stereoPair.setBounds(438,16,190,30);addSource.setBounds(648,16,172,30);
        for(int i=0;i<4;++i)
        {
            auto& x=rows[(size_t)i];const int y=95+i*55;x.enabled.setBounds(18,y,70,40);
            x.x.setBounds(95,y,100,42);x.y.setBounds(205,y,100,42);x.z.setBounds(315,y,100,42);
            x.gain.setBounds(425,y,120,42);x.left.setBounds(555,y,120,42);x.right.setBounds(685,y,120,42);
        }
    }
private:
    struct Row {juce::ToggleButton enabled;juce::Slider x,y,z,gain,left,right;};
    FullReflectionReverbProcessor& processor;std::array<Row,4> rows;
    juce::ToggleButton useSources;juce::TextButton stereoPair,addSource;bool loading=false;
    std::array<fr::Vec3,4> displayedPositions {};
    float value(const char* id)const{return processor.apvts.getRawParameterValue(id)->load();}
    void refresh()
    {
        loading=true;const auto s=processor.sourceScene();useSources.setToggleState(processor.sourceSceneEnabled(),juce::dontSendNotification);
        bool anyFree=false;
        for(int i=0;i<4;++i)
        {
            const auto& x=s.sources[(size_t)i];auto& r=rows[(size_t)i];anyFree|=!x.enabled;
            r.enabled.setToggleState(x.enabled,juce::dontSendNotification);
            r.x.setRange(.2,std::max(.2f,value(IDs::roomWidth)-.2f),.01);r.y.setRange(.2,std::max(.2f,value(IDs::roomDepth)-.2f),.01);r.z.setRange(.2,std::max(.2f,value(IDs::roomHeight)-.2f),.01);
            r.x.setValue(x.position.x,juce::dontSendNotification);r.y.setValue(x.position.y,juce::dontSendNotification);r.z.setValue(x.position.z,juce::dontSendNotification);
            r.gain.setValue(juce::Decibels::gainToDecibels(x.gain,-60.f),juce::dontSendNotification);
            r.left.setValue(x.routeL,juce::dontSendNotification);r.right.setValue(x.routeR,juce::dontSendNotification);
            displayedPositions[(size_t)i]={(float)r.x.getValue(),(float)r.y.getValue(),(float)r.z.getValue()};
        }
        addSource.setEnabled(anyFree);loading=false;
    }
    void commit()
    {
        if(loading)return;auto s=processor.requestedSourceScene();
        for(int i=0;i<4;++i)
        {
            auto& x=s.sources[(size_t)i];auto& r=rows[(size_t)i];const auto& shown=displayedPositions[(size_t)i];
            x.enabled=r.enabled.getToggleState();if(x.enabled&&x.id==0)x.id=(uint32_t)i+1;
            if(std::abs(r.x.getValue()-shown.x)>1e-5)x.position.x=(float)r.x.getValue();
            if(std::abs(r.y.getValue()-shown.y)>1e-5)x.position.y=(float)r.y.getValue();
            if(std::abs(r.z.getValue()-shown.z)>1e-5)x.position.z=(float)r.z.getValue();
            x.gain=juce::Decibels::decibelsToGain((float)r.gain.getValue(),-60.f);x.routeL=(float)r.left.getValue();x.routeR=(float)r.right.getValue();
        }
        processor.setSourceScene(s,useSources.getToggleState());refresh();
    }
    void timerCallback() override{if(!juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()&&!hasKeyboardFocus(true))refresh();}
};
class SourceSceneWindow final : public juce::DialogWindow
{
public:
    explicit SourceSceneWindow(FullReflectionReverbProcessor& p):DialogWindow("Virtual point sources",juce::Colour(0xff17202d),true)
    {setUsingNativeTitleBar(true);setContentOwned(new SourceScenePanel(p),true);centreWithSize(840,400);setVisible(true);}
    void closeButtonPressed()override{setVisible(false);}
};
