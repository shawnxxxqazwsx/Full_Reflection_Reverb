// Actual JUCE control/state integration checks and component snapshots.
// Run under Xvfb for native Sources-window close/reopen coverage.
#include "PluginEditor.h"
#include "SourceScenePanel.h"
#include "PositionPad.h"
#include "PlanGeometry.h"
#include "ConsoleKnob.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cmath>
#include <cstdio>
#include <limits>

namespace
{
int failures = 0, checks = 0;
void check (bool ok, const juce::String& description)
{
    ++checks; failures += ok ? 0 : 1;
    std::printf ("%s %s\n", ok ? "PASS" : "FAIL", description.toRawUTF8());
    std::fflush (stdout);
}
bool near (float a, float b, float tolerance = 0.0002f) { return std::abs (a-b) < tolerance; }
void pump (int ms = 40) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

template <typename T> T* find (juce::Component& root)
{
    if (auto* match = dynamic_cast<T*> (&root)) return match;
    for (auto* child : root.getChildren()) if (auto* match = find<T> (*child)) return match;
    return nullptr;
}
juce::Button* button (juce::Component& root, const juce::String& name)
{
    for (auto* child : root.getChildren())
    {
        if (auto* b = dynamic_cast<juce::Button*> (child)) if (b->getButtonText() == name) return b;
        if (auto* b = button (*child, name)) return b;
    }
    return nullptr;
}
juce::Component* titled (juce::Component& root, const juce::String& title)
{
    if (root.getTitle() == title) return &root;
    for (auto* child : root.getChildren()) if (auto* match = titled(*child,title)) return match;
    return nullptr;
}
void enterText (juce::Slider& slider, const juce::String& text)
{
    slider.showTextBox();
    auto* editor=find<juce::TextEditor>(slider);
    check(editor!=nullptr,"slider creates its actual text-entry editor");
    if(editor)editor->setText(text,false);
    slider.hideTextBox(false);
}
void click (juce::Component& root, const juce::String& name)
{
    auto* b = button (root, name);
    check (b != nullptr && b->isEnabled(), "clickable control: " + name);
    if (b != nullptr && b->isEnabled()) { b->triggerClick(); pump(250); }
}
std::vector<juce::Slider*> sliders (juce::Component& panel)
{
    std::vector<juce::Slider*> result;
    for (auto* c : panel.getChildren()) if (auto* s = dynamic_cast<juce::Slider*> (c)) result.push_back (s);
    return result;
}
float param (FullReflectionReverbProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
void parameter (FullReflectionReverbProcessor& p, const char* id, float value)
{
    auto* parameter = p.apvts.getParameter (id);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}
bool sameScene (const fr::MultiSourceScene& a, const fr::MultiSourceScene& b)
{
    for (size_t i = 0; i < a.sources.size(); ++i)
    {
        const auto& x = a.sources[i]; const auto& y = b.sources[i];
        if (x.id != y.id || x.enabled != y.enabled || !near(x.position.x,y.position.x)
            || !near(x.position.y,y.position.y) || !near(x.position.z,y.position.z)
            || !near(x.gain,y.gain) || !near(x.routeL,y.routeL) || !near(x.routeR,y.routeR)) return false;
    }
    return true;
}
bool dspProjectionAgrees (FullReflectionReverbProcessor& p)
{
    fr::IsmConfig config;
    config.lx=param(p,IDs::roomWidth);config.ly=param(p,IDs::roomDepth);config.lz=param(p,IDs::roomHeight);
    config.planShape=(fr::PlanShape)(int)param(p,IDs::planShape);config.order=0;
    const auto built=fr::MultiSourceRoom::buildScene(config,p.requestedSourceScene());
    for(const auto& effective:p.sourceScene().sources)
    {
        if(!effective.enabled)continue;
        bool matched=false;
        for(const auto& source:built->scene.sources)if(source.id==effective.id)
            matched=near(source.position.x,effective.position.x)&&near(source.position.y,effective.position.y)&&near(source.position.z,effective.position.z);
        if(!matched)return false;
    }
    return true;
}
int active (const fr::MultiSourceScene& scene)
{
    int n = 0; for (const auto& source : scene.sources) n += source.enabled ? 1 : 0; return n;
}
void snapshot (juce::Component& component, const juce::File& directory, const juce::String& name)
{
    const auto image = component.createComponentSnapshot (component.getLocalBounds(), true, 1.0f);
    const auto path = directory.getChildFile (name + ".png");
    path.deleteFile(); juce::FileOutputStream out (path); juce::PNGImageFormat png;
    check (image.isValid() && out.openedOk() && png.writeImageToStream (image, out), "actual component PNG: " + path.getFullPathName());
}
void drag (PositionPad& pad, juce::Point<float> start, juce::Point<float> delta, bool shift = false)
{
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    auto time = juce::Time::getCurrentTime();
    const juce::ModifierKeys mods (juce::ModifierKeys::leftButtonModifier | (shift ? juce::ModifierKeys::shiftModifier : 0));
    auto event = [&] (juce::Point<float> pos, juce::ModifierKeys keys)
    {
        time = time + juce::RelativeTime::milliseconds(40);
        return juce::MouseEvent (source, pos, keys, 1.f, 0.f, 0.f, 0.f, 0.f, &pad, &pad, time, start, time, 1, true);
    };
    pad.mouseDown (event(start, mods)); pad.mouseDrag (event(start + delta, mods)); pad.mouseUp (event(start + delta, {}));
}
void doubleClick (PositionPad& pad, juce::Point<float> point)
{
    auto source=juce::Desktop::getInstance().getMainMouseSource();const auto time=juce::Time::getCurrentTime();
    const juce::MouseEvent event(source,point,juce::ModifierKeys::leftButtonModifier,1.f,0.f,0.f,0.f,0.f,
                                 &pad,&pad,time,point,time,2,false);
    pad.mouseDown(event);pad.mouseUp(event);
}
// Independent conversion matches the public room-plan convention, not a private test hook.
juce::Point<float> screenPoint (PositionPad& pad, FullReflectionReverbProcessor& p, float x, float y)
{
    auto area = pad.getLocalBounds().toFloat().reduced(1.6f);
    area.removeFromTop(36); area.removeFromBottom(30); area = area.reduced(12,0);
    const float w = param(p,IDs::roomWidth), d = param(p,IDs::roomDepth);
    const float scale = std::min(area.getWidth()/w,area.getHeight()/d);
    auto room = juce::Rectangle<float>(w*scale,d*scale).withCentre(area.getCentre());
    return { room.getX()+x*scale, room.getBottom()-y*scale };
}
struct HostObserver final : juce::AudioProcessorListener
{
    int changes = 0;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const juce::AudioProcessorListener::ChangeDetails& details) override
    { if (details.nonParameterStateChanged) ++changes; }
};
bool containedChildren (juce::Component& component)
{
    for (auto* c : component.getChildren()) if (c->isVisible() && !component.getLocalBounds().contains(c->getBounds())) return false;
    return true;
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File output (argc > 1 ? argv[1] : "validation/ui"); output.createDirectory();
    std::printf("DISPLAY=%s\n",std::getenv("DISPLAY") ? std::getenv("DISPLAY") : "<unset>");
    auto processor = std::make_unique<FullReflectionReverbProcessor>(); auto& p = *processor;
    HostObserver host; p.addListener(&host);
    check(!p.sourceSceneEnabled(),"fresh processor starts in legacy disabled mode");
    SourceScenePanel panel(p); panel.setVisible(true);
    auto controls = sliders(panel);
    check(controls.size()==24,"panel exposes six editable controls for each of four source rows");
    if(controls.size()!=24) return 2;
    check(containedChildren(panel),"panel children fit its 840 x 400 content area");
    check(!button(panel,"Physical point sources (stereo output)")->getToggleState(),"legacy mode is visibly disabled");
    snapshot(panel,output,"sources-legacy");

    click(panel,"Physical point sources (stereo output)");
    check(p.sourceSceneEnabled(),"mode toggle enables actual processor scene");
    click(panel,"Stereo pair: 1 m");
    auto scene = p.sourceScene();
    check(active(scene)==2 && near(scene.sources[1].position.x-scene.sources[0].position.x,1.f),"stereo preset creates two physical points separated by 1 metre");
    check(near(scene.sources[0].gain,.5f) && near(scene.sources[1].gain,.5f)
          && near(scene.sources[0].routeL,1) && near(scene.sources[0].routeR,0)
          && near(scene.sources[1].routeL,0) && near(scene.sources[1].routeR,1),"stereo preset assigns half gain and independent L/R inputs");
    check(host.changes>=2,"source mode and preset changes notify host about non-parameter state");
    const auto firstId=scene.sources[0].id, secondId=scene.sources[1].id;
    click(panel,"Add source"); click(panel,"Add source");
    check(active(p.sourceScene())==4,"Add source fills both free slots");
    check(!button(panel,"Add source")->isEnabled(),"Add source disables at four sources");
    click(panel,"S3");
    check(active(p.sourceScene())==3 && !p.sourceScene().sources[2].enabled,"row toggle removes S3 from active scene");
    const auto reusedId=p.sourceScene().sources[2].id;
    click(panel,"Add source");
    check(p.sourceScene().sources[2].enabled && p.sourceScene().sources[2].id==reusedId,"Add source reuses disabled slot while retaining its identity");

    controls[0]->setValue(1.25,juce::sendNotificationSync);
    controls[1]->setValue(2.25,juce::sendNotificationSync);
    controls[2]->setValue(1.35,juce::sendNotificationSync);
    controls[3]->setValue(-9,juce::sendNotificationSync);
    controls[4]->setValue(-.35,juce::sendNotificationSync);
    controls[5]->setValue(.65,juce::sendNotificationSync);
    scene=p.sourceScene(); const auto& row=scene.sources[0];
    check(near(row.position.x,1.25) && near(row.position.y,2.25) && near(row.position.z,1.35),"S1 X/Y/Z edits change processor coordinates");
    check(near(row.gain,juce::Decibels::decibelsToGain(-9.f)) && near(row.routeL,-.35) && near(row.routeR,.65),"S1 gain and signed L/R weights commit correctly");
    check(row.id==firstId && scene.sources[1].id==secondId,"row editing preserves persistent source IDs");

    controls[6]->setValue(4.25,juce::sendNotificationSync);
    controls[7]->setValue(1.25,juce::sendNotificationSync);
    controls[8]->setValue(2.05,juce::sendNotificationSync);
    controls[9]->setValue(-3,juce::sendNotificationSync);
    controls[10]->setValue(.2,juce::sendNotificationSync);
    controls[11]->setValue(.8,juce::sendNotificationSync);
    check(near(p.sourceScene().sources[1].position.x,4.25) && near(p.sourceScene().sources[0].position.x,1.25),"second-row editing leaves first physical source unchanged");
    snapshot(panel,output,"sources-four-edited");

    juce::MemoryBlock saved; p.getStateInformation(saved);
    auto restored=std::make_unique<FullReflectionReverbProcessor>();
    restored->setStateInformation(saved.getData(),(int)saved.getSize());
    check(restored->sourceSceneEnabled() && sameScene(restored->sourceScene(),p.sourceScene()),"state reload preserves enabled mode, all IDs, positions, gains, routes and row enables");
    { SourceScenePanel reopened(*restored); reopened.setVisible(true); auto readback=sliders(reopened);
      check(near((float)readback[0]->getValue(),1.25) && near((float)readback[9]->getValue(),-3.f)
            && near((float)readback[4]->getValue(),-.35f),"reopened panel displays restored coordinates, gain and routing"); }

    click(panel,"Physical point sources (stereo output)");
    auto disabledScene=p.sourceScene(); p.getStateInformation(saved);
    restored->setStateInformation(saved.getData(),(int)saved.getSize());
    check(!restored->sourceSceneEnabled() && sameScene(restored->sourceScene(),disabledScene),"disabled-mode save retains scene for later re-enable");
    click(panel,"Physical point sources (stereo output)");
    auto legacy=p.apvts.copyState(); if(auto node=legacy.getChildWithName("SourceScene");node.isValid()) legacy.removeChild(node,nullptr);
    if(auto xml=legacy.createXml()) juce::AudioProcessor::copyXmlToBinary(*xml,saved);
    restored->setStateInformation(saved.getData(),(int)saved.getSize());
    check(!restored->sourceSceneEnabled(),"loading legacy state with no SourceScene disables physical-source mode");

    auto editor=std::make_unique<FullReflectionReverbEditor>(p); editor->setVisible(true); editor->setUiScalePercent(100);
    check(button(*editor,"Sources")!=nullptr,"actual editor exposes Sources entry point");
    if(auto* entry=button(*editor,"Sources"))
        check(editor->getComponentAt(editor->getLocalPoint(entry,entry->getLocalBounds().getCentre()))==entry,
              "Sources header button receives hit testing without being covered by another editor page");
    snapshot(*editor,output,"editor-master-100");
    click(*editor,"Advanced");
    auto* pad=find<PositionPad>(*editor);
    check(pad!=nullptr && pad->isVisible(),"Advanced tab exposes actual PositionPad");
    if(pad)
    {
        // Keep the two other sources out of the way so hit testing is unambiguous.
        auto two=p.sourceScene(); two.sources[2].enabled=false;two.sources[3].enabled=false;
        two.sources[0].position={1.25f,2.25f,1.35f};two.sources[1].position={3.25f,1.25f,2.05f};p.setSourceScene(two,true);
        const auto before=p.sourceScene(); const auto legacyX=param(p,IDs::srcX), legacyY=param(p,IDs::srcY),listenerX=param(p,IDs::lisX);
        drag(*pad,screenPoint(*pad,p,1.25f,2.25f),{35.f,-15.f});
        auto after=p.sourceScene();
        check(after.sources[0].position.x>before.sources[0].position.x && after.sources[0].position.y>before.sources[0].position.y
              && near(after.sources[1].position.x,before.sources[1].position.x),"dragging S1 moves only first physical source");
        check(near(param(p,IDs::srcX),legacyX) && near(param(p,IDs::srcY),legacyY) && near(param(p,IDs::lisX),listenerX),"physical-source drag leaves legacy coordinates and listener unchanged");
        const auto s1=after.sources[0]; const auto s2=after.sources[1];
        drag(*pad,screenPoint(*pad,p,s2.position.x,s2.position.y),{-25.f,-20.f}); after=p.sourceScene();
        check(after.sources[1].position.x<s2.position.x && after.sources[1].position.y>s2.position.y
              && near(after.sources[0].position.x,s1.position.x) && near(after.sources[0].position.y,s1.position.y),"clicking and dragging S2 selects and moves the second source independently");
        const auto beforeKey=after.sources[1].position.x;pad->keyPressed(juce::KeyPress(juce::KeyPress::rightKey));
        check(near(p.sourceScene().sources[1].position.x,beforeKey+.05f),"arrow key nudges selected physical source by 5 cm");
        const auto sourcesBeforeListener=p.sourceScene();const auto listenerBefore=param(p,IDs::lisX);
        drag(*pad,pad->markerPosition(false),{-24.f,10.f});
        check(param(p,IDs::lisX)<listenerBefore && sameScene(sourcesBeforeListener,p.sourceScene()),"listener drag updates listener without editing any physical source");
        const auto misses=p.sourceScene();drag(*pad,{2.f,2.f},{30.f,30.f});
        check(sameScene(misses,p.sourceScene()),"click/drag outside markers leaves all sources untouched");
        snapshot(*editor,output,"editor-advanced-two-sources-100");
        for(int scale:{75,125,150,200}){editor->setUiScalePercent(scale);snapshot(*editor,output,"editor-advanced-"+juce::String(scale));}
        editor->setUiScalePercent(100);

        pump(250);
        auto* sourceHeight=dynamic_cast<fr::ui::ConsoleKnob*>(titled(*editor,"Src Height"));
        check(sourceHeight!=nullptr&&!sourceHeight->isEnabled(),"legacy Src Height knob is disabled in physical-source mode");

        p.setSourceScene(p.sourceScene(),false);pump(250);
        check(sourceHeight!=nullptr&&sourceHeight->isEnabled(),"legacy Src Height knob re-enables when physical-source mode is disabled");
        const auto physicalBefore=p.sourceScene();const auto oldX=param(p,IDs::srcX);
        drag(*pad,pad->markerPosition(true),{20.f,0.f});
        check(param(p,IDs::srcX)>oldX && sameScene(physicalBefore,p.sourceScene()),"legacy disabled mode drags the legacy source without modifying stored physical sources");
        p.setSourceScene(p.sourceScene(),true);

        // A saved stereo source scene remains stored while a host uses a non-stereo bus.
        const auto stereoLayout=p.getBusesLayout();auto nonStereoLayout=stereoLayout;
        nonStereoLayout.outputBuses.getReference(0)=juce::AudioChannelSet::ambisonic(1);
        const auto requestedBeforeLayout=p.requestedSourceScene();
        check(p.setBusesLayout(nonStereoLayout)&&p.getTotalNumOutputChannels()==4,
              "host accepts supported four-channel first-order ambisonic output");
        pump(250);
        check(p.sourceSceneEnabled()&&sameScene(requestedBeforeLayout,p.requestedSourceScene()),
              "non-stereo layout preserves the requested stereo scene and enabled flag");
        check(sourceHeight!=nullptr&&sourceHeight->isEnabled(),
              "non-stereo layout enables legacy Src Height even with requested source mode enabled");
        check(pad->markerPosition(true).getDistanceFrom(screenPoint(*pad,p,param(p,IDs::srcX),param(p,IDs::srcY)))<.01f,
              "non-stereo plan marker follows the legacy source coordinates");
        const auto legacyBeforeFoa=param(p,IDs::srcX);
        drag(*pad,pad->markerPosition(true),{10.f,0.f});
        check(param(p,IDs::srcX)>legacyBeforeFoa&&sameScene(requestedBeforeLayout,p.requestedSourceScene()),
              "non-stereo plan drag changes legacy source without modifying stored physical sources");
        if(sourceHeight)sourceHeight->dial().setValue(2.2,juce::sendNotificationSync);
        check(near(param(p,IDs::srcZ),2.2f)&&sameScene(requestedBeforeLayout,p.requestedSourceScene()),
              "non-stereo Src Height edits legacy height without modifying stored physical sources");
        snapshot(*editor,output,"editor-foa-legacy-source");
        check(p.setBusesLayout(stereoLayout)&&p.getTotalNumOutputChannels()==2,
              "host restores the original stereo output layout");
        pump(250);
        check(p.sourceSceneEnabled()&&sameScene(requestedBeforeLayout,p.requestedSourceScene())
              &&sourceHeight!=nullptr&&!sourceHeight->isEnabled(),
              "stereo return restores physical-source controls without changing requested scene");
        const auto sourceBeforeReturnDrag=p.sourceScene().sources[0].position;
        const auto legacyAfterFoa=param(p,IDs::srcX);
        drag(*pad,screenPoint(*pad,p,sourceBeforeReturnDrag.x,sourceBeforeReturnDrag.y),{10.f,0.f});
        check(p.sourceScene().sources[0].position.x>sourceBeforeReturnDrag.x&&near(param(p,IDs::srcX),legacyAfterFoa),
              "stereo return restores independent physical marker dragging and leaves legacy source unchanged");
        snapshot(*editor,output,"editor-stereo-source-restored");
    }

    if(std::getenv("DISPLAY")!=nullptr)
    {
        click(*editor,"Sources");SourceSceneWindow* window=nullptr;
        for(int i=0;i<juce::TopLevelWindow::getNumTopLevelWindows();++i)
            if(auto* w=dynamic_cast<SourceSceneWindow*>(juce::TopLevelWindow::getTopLevelWindow(i)))window=w;
        check(window!=nullptr && window->isVisible(),"Sources button opens actual native dialog");
        if(window){window->closeButtonPressed();check(!window->isVisible(),"Sources dialog closes");click(*editor,"Sources");check(window->isVisible(),"Sources dialog reopens from same editor");
            if(auto* content=window->getContentComponent())snapshot(*content,output,"sources-window-reopened");window->closeButtonPressed();}
    }
    else std::printf("SKIP native Sources window close/reopen: DISPLAY is unset\n");

    // Room automation preserves placement targets while the effective scene stays inside the room.
    auto large=p.sourceScene();large.sources[0].enabled=true;large.sources[0].position={5.5f,3.5f,2.6f};p.setSourceScene(large,true);
    parameter(p,IDs::roomWidth,2);parameter(p,IDs::roomDepth,2);parameter(p,IDs::roomHeight,2);pump(250);
    const auto resized=p.sourceScene().sources[0];
    check(resized.position.x<=1.8002f && resized.position.y<=1.8002f && resized.position.z<=1.8002f,
          "room shrink clamps effective physical coordinates to new bounds (got "+juce::String(resized.position.x,2)+", "+juce::String(resized.position.y,2)+", "+juce::String(resized.position.z,2)+")");
    check(dspProjectionAgrees(p),"shrunk-room UI positions exactly match actual DSP scene builder positions");
    { SourceScenePanel small(p); auto fields=sliders(small);
      check(near((float)fields[0]->getValue(),resized.position.x) && near((float)fields[1]->getValue(),resized.position.y),"after room shrink panel displays same coordinates as processor scene");
      snapshot(small,output,"sources-after-room-shrink"); }
    if(pad)snapshot(*editor,output,"editor-after-room-shrink");

    // Save while clipped; expansion must restore the same placement independently of UI reads.
    p.getStateInformation(saved);restored->setStateInformation(saved.getData(),(int)saved.getSize());
    const auto restoredSmall=restored->sourceScene().sources[0].position;
    check(near(restoredSmall.x,1.8f)&&near(restoredSmall.y,1.8f)&&near(restoredSmall.z,1.8f),
          "state reload in a small room presents the same effective source position");
    parameter(*restored,IDs::roomWidth,6);parameter(*restored,IDs::roomDepth,4);parameter(*restored,IDs::roomHeight,3);
    const auto restoredLarge=restored->sourceScene().sources[0].position;
    check(near(restoredLarge.x,5.5f)&&near(restoredLarge.y,3.5f)&&near(restoredLarge.z,2.6f),
          "save/reload while clipped preserves hidden placement targets for later room expansion");
    { SourceScenePanel small(p);auto fields=sliders(small);
      fields[3]->setValue(-7,juce::sendNotificationSync);fields[4]->setValue(.45,juce::sendNotificationSync);
      click(small,"S1");click(small,"S1");
      click(small,"Physical point sources (stereo output)");click(small,"Physical point sources (stereo output)"); }
    parameter(p,IDs::roomWidth,6);parameter(p,IDs::roomDepth,4);parameter(p,IDs::roomHeight,3);
    const auto expanded=p.sourceScene().sources[0];
    check(near(expanded.position.x,5.5f)&&near(expanded.position.y,3.5f)&&near(expanded.position.z,2.6f)
          &&near(expanded.gain,juce::Decibels::decibelsToGain(-7.f))&&near(expanded.routeL,.45f),
          "gain/routing and enable toggles while clipped retain all hidden position targets on expansion");
    check(near(expanded.position.x,restoredLarge.x)&&near(expanded.position.y,restoredLarge.y)&&near(expanded.position.z,restoredLarge.z),
          "expanded placement is invariant to panel reads, unrelated edits and save/reload");
    parameter(p,IDs::roomWidth,2);parameter(p,IDs::roomDepth,2);parameter(p,IDs::roomHeight,2);
    { SourceScenePanel small(p);auto fields=sliders(small);fields[0]->setValue(1.2,juce::sendNotificationSync); }
    parameter(p,IDs::roomWidth,6);parameter(p,IDs::roomDepth,4);parameter(p,IDs::roomHeight,3);
    const auto axisEdited=p.sourceScene().sources[0].position;
    check(near(axisEdited.x,1.2f)&&near(axisEdited.y,3.5f)&&near(axisEdited.z,2.6f),
          "explicit X edit while clipped changes only X target and preserves hidden Y/Z targets");
    parameter(p,IDs::roomWidth,2);parameter(p,IDs::roomDepth,2);parameter(p,IDs::roomHeight,2);

    auto isolated=p.requestedSourceScene();isolated.sources[0].position={5.5f,3.5f,2.6f};
    isolated.sources[1].enabled=true;isolated.sources[1].position={.65f,3.5f,2.4f};
    isolated.sources[2].enabled=false;isolated.sources[3].enabled=false;p.setSourceScene(isolated,true);
    {SourceScenePanel small(p);click(small,"Add source");}
    auto targets=p.requestedSourceScene();
    check(near(targets.sources[0].position.x,5.5f)&&near(targets.sources[0].position.z,2.6f)
          &&near(targets.sources[1].position.y,3.5f)&&near(targets.sources[1].position.z,2.4f),
          "adding a source while clipped preserves existing sources' hidden placement targets");
    if(pad)
    {
        drag(*pad,screenPoint(*pad,p,1.8f,1.8f),{-20.f,0.f});targets=p.requestedSourceScene();
        check(targets.sources[0].position.x<1.8f&&near(targets.sources[0].position.y,3.5f)&&near(targets.sources[0].position.z,2.6f)
              &&near(targets.sources[1].position.y,3.5f)&&near(targets.sources[1].position.z,2.4f),
              "horizontal drag of a clipped marker preserves hidden Y/Z and other sources' hidden targets");
        const auto position=p.sourceScene().sources[0].position;
        doubleClick(*pad,screenPoint(*pad,p,position.x,position.y));targets=p.requestedSourceScene();
        check(near(targets.sources[0].position.x,param(p,IDs::srcX))&&near(targets.sources[0].position.z,param(p,IDs::srcZ))
              &&near(targets.sources[1].position.y,3.5f)&&near(targets.sources[1].position.z,2.4f),
              "double-click reset changes only selected source and preserves other hidden targets");
    }

    // User-entered out-of-range values pass through the real Slider range clamp.
    { SourceScenePanel bounded(p);bounded.setVisible(true);auto fields=sliders(bounded);
      enterText(*fields[0],"999 m"); enterText(*fields[1],"-999 m");
      enterText(*fields[3],"999 dB");enterText(*fields[4],"-999");enterText(*fields[5],"999");
      const auto x=p.sourceScene().sources[0];check(near(x.position.x,1.8f) && near(x.position.y,.2f)
        && near(x.gain,juce::Decibels::decibelsToGain(12.f)) && near(x.routeL,-1) && near(x.routeR,1),"panel clamps coordinate/gain/routing edits to advertised bounds"); }
    auto malformed=p.sourceScene();malformed.sources[0].position={std::numeric_limits<float>::quiet_NaN(),-1000.f,std::numeric_limits<float>::infinity()};
    malformed.sources[0].gain=std::numeric_limits<float>::quiet_NaN();malformed.sources[0].routeL=std::numeric_limits<float>::infinity();malformed.sources[0].routeR=-99;
    malformed.sources[1].id=malformed.sources[0].id;malformed.sources[1].enabled=true;p.setSourceScene(malformed,true);
    const auto safe=p.sourceScene();const auto& x=safe.sources[0];
    check(std::isfinite(x.position.x)&&std::isfinite(x.position.y)&&std::isfinite(x.position.z)
          && x.position.x>=.2f&&x.position.x<=1.8f&&x.position.y>=.2f&&x.position.y<=1.8f&&x.position.z>=.2f&&x.position.z<=1.8f
          && near(x.gain,0)&&near(x.routeL,0)&&near(x.routeR,-1),"non-finite and out-of-range API input is sanitized");
    check(safe.sources[0].id!=0&&safe.sources[1].id!=safe.sources[0].id,"duplicate IDs are repaired before scene publication");
    parameter(p,IDs::roomWidth,6);parameter(p,IDs::roomDepth,4);parameter(p,IDs::roomHeight,3);
    auto corner=p.sourceScene();corner.sources[0].position={.25f,.25f,1.5f};p.setSourceScene(corner,true);
    parameter(p,IDs::planShape,(float)fr::PlanShape::ellipse);pump(250);
    const auto changedShape=p.sourceScene().sources[0].position;
    check(fr::planGeo::listenerInsideShape(fr::PlanShape::ellipse,6,4,changedShape.x,changedShape.y),
          "changing room plan from rectangular to ellipse clamps existing physical source into the actual plan");
    check(dspProjectionAgrees(p),"polygonal-plan UI positions exactly match actual DSP scene builder positions");
    p.setSourceScene(p.sourceScene(),true);
    const auto recommitted=p.sourceScene().sources[0].position;
    check(fr::planGeo::listenerInsideShape(fr::PlanShape::ellipse,6,4,recommitted.x,recommitted.y),
          "explicit source edit clamps into polygonal room plan");
    p.removeListener(&host);editor.reset();
    std::printf("RESULT %d checks, %d failures\n",checks,failures);
    return failures==0?0:1;
}
