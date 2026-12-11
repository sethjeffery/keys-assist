// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativePadProcessor.h"
#include "GenerativePadEditor.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAILED line %d: %s\n",__LINE__,#x); std::exit(1); } } while(false)
static void set(GenerativePadProcessor& p,const char* id,float value) {
    auto* parameter=p.parameters.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
struct RootFeedback : juce::AudioProcessorParameter::Listener {
    std::vector<char> events;
    float value=-1;
    void parameterValueChanged(int,float next) override { events.push_back('V'); value=next; }
    void parameterGestureChanged(int,bool starting) override { events.push_back(starting ? 'B' : 'E'); }
};
struct Playhead:juce::AudioPlayHead {
    bool playing=true; int64_t sample=0; bool available=true;
    juce::Optional<PositionInfo> getPosition() const override {
        if (!available) return {};
        PositionInfo p; p.setIsPlaying(playing); p.setTimeInSamples(sample); p.setBpm(90); return p;
    }
};
static void testVariationDial() {
    keys_assist::RangeDial dial;
    dial.setSize(112,80);
    dial.base.setRange(0,100,.5);
    dial.base.setValue(50);
    dial.variation.setRange(0,100,.5);
    auto mouse=[&](double proportion) {
        const auto time=juce::Time::getCurrentTime();
        const auto angle=juce::MathConstants<double>::pi*(1.25+1.5*proportion);
        const juce::Point<float> point{56+29*(float)std::sin(angle),32-29*(float)std::cos(angle)};
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,
            juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,&dial,&dial,time,point,time,1,true);
    };
    dial.mouseDown(mouse(.5));
    dial.mouseDrag(mouse(.75));
    CHECK(dial.variation.getValue()==25 && dial.base.getValue()==50);
    dial.mouseUp(mouse(.75));

    // The handle stays at the selected arc endpoint after release and can cross the base.
    dial.mouseDown(mouse(.75));
    dial.mouseDrag(mouse(.25));
    CHECK(dial.variation.getValue()==25 && dial.base.getValue()==50);
    dial.mouseUp(mouse(.25));

    dial.mouseDown(mouse(.25));
    dial.mouseDrag(mouse(.49));
    CHECK(dial.variation.getValue()==0 && dial.base.getValue()==50);
    dial.mouseUp(mouse(.49));

    // Movement's cube-root dial positions are inverted before measuring variation.
    dial.expandLowValues=true;
    dial.base.setRange(.1,60,.05);
    dial.variation.setRange(0,59.9,.05);
    dial.base.setValue(10);
    dial.variation.setValue(5);
    auto position=[](double seconds) { return std::cbrt((seconds-.1)/59.9); };
    // The previous drag left the dial on the lower side.
    dial.mouseDown(mouse(position(5)));
    dial.mouseDrag(mouse(position(25)));
    CHECK(std::abs(dial.variation.getValue()-15)<.001 && std::abs(dial.base.getValue()-10)<.001);
    dial.mouseUp(mouse(position(25)));

    dial.mouseDown(mouse(position(25)));
    dial.mouseDrag(mouse(position(40)));
    CHECK(std::abs(dial.variation.getValue()-30)<.001 && std::abs(dial.base.getValue()-10)<.001);
    dial.mouseUp(mouse(position(40)));

    // A clipped endpoint remains the visible and interactive handle.
    dial.mouseDown(mouse(position(40)));
    dial.mouseDrag(mouse(1));
    CHECK(std::abs(dial.variation.getValue()-50)<.001 && std::abs(dial.base.getValue()-10)<.001);
    dial.mouseUp(mouse(1));
    dial.variation.setValue(55);
    dial.mouseDown(mouse(1));
    dial.mouseDrag(mouse(position(30)));
    CHECK(std::abs(dial.variation.getValue()-20)<.001 && std::abs(dial.base.getValue()-10)<.001);
    dial.mouseUp(mouse(position(30)));

    dial.variation.setRange(0,100,.5);
    dial.variation.setValue(10);
    dial.setSyncSteps(generative::divisionCount-1);
    const juce::KeyPress adjustVariation(juce::KeyPress::rightKey,juce::ModifierKeys::shiftModifier,0);
    CHECK(!dial.keyPressed(adjustVariation) && dial.variation.getValue()==10);
    dial.setSyncSteps(0);
    CHECK(dial.keyPressed(adjustVariation) && dial.variation.getValue()==10.5);
}

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    testVariationDial();
    GenerativePadProcessor p; p.prepareToPlay(1000,128);
    juce::AudioBuffer<float> audio(0,128); juce::MidiBuffer midi; midi.ensureSize(65536);
    p.processBlock(audio,midi); CHECK(midi.isEmpty()); CHECK(!p.running.load());
    const int defaultCCs[]={1,11,2,3};
    for (int i=0;i<4;++i) {
        using Slots=keys_assist::ModulationParameters;
        CHECK(p.parameters.getRawParameterValue(Slots::id(i,0))->load()==0);
        CHECK(p.parameters.getRawParameterValue(Slots::id(i,1))->load()==defaultCCs[i]);
    }
    CHECK(p.parameters.getRawParameterValue("chordMovement")->load()==0);
    CHECK(p.parameters.getRawParameterValue("passThrough")->load()==0);
    set(p,"passThrough",1); // Exercise handing an already-playing pitch to a performer.
    set(p,"mode",1); set(p,"run",1); p.processBlock(audio,midi); CHECK(p.running.load());
    CHECK(p.parameters.getRawParameterValue("velocityBase")->load()==100);
    CHECK(p.parameters.getRawParameterValue("velocityVariation")->load()==10);
    int pitch=-1;
    for (auto m:midi) if (m.getMessage().isNoteOn()) pitch=m.getMessage().getNoteNumber();
    CHECK(pitch>=0);
    for (auto m:midi) if (m.getMessage().isNoteOn()) {
        const auto message=m.getMessage();
        CHECK(message.getVelocity()>=90 && message.getVelocity()<=110);
        CHECK(p.noteVelocities[(size_t)(message.getNoteNumber()-generative::firstPitch)].load()==message.getVelocity());
    }
    // Hand off the same pitch/channel before forwarding the performer's note-on.
    midi.clear(); midi.addEvent(juce::MidiMessage::noteOn(1,pitch,(juce::uint8)100),0);
    p.processBlock(audio,midi);
    bool off=false,on=false;
    for (auto m:midi) {
        auto message=m.getMessage();
        if (message.isNoteOff() && message.getNoteNumber()==pitch) { CHECK(!on); off=true; }
        if (message.isNoteOn() && message.getNoteNumber()==pitch) { CHECK(off); on=true; }
    }
    CHECK(off && on);
    CHECK(p.noteVelocities[(size_t)(pitch-generative::firstPitch)].load()==0);
    midi.clear(); set(p,"run",0); p.processBlock(audio,midi); CHECK(!p.running.load());
    // State restores settings and always disables saved manual Run.
    set(p,"root",7); set(p,"lfo2_enabled",1); p.togglePitch(36); p.toggleLock(36);
    const auto savedPitches=p.selectedPitches(); set(p,"run",1);
    set(p,"velocityBase",57.5); set(p,"velocityVariation",15.5);
    juce::MemoryBlock state; p.getStateInformation(state);
    GenerativePadProcessor restored; restored.prepareToPlay(1000,128); restored.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(restored.parameters.getRawParameterValue("root")->load()==7);
    CHECK(restored.parameters.getRawParameterValue("lfo2_enabled")->load()==1);
    CHECK(restored.parameters.getRawParameterValue("velocityBase")->load()==57.5);
    CHECK(restored.parameters.getRawParameterValue("velocityVariation")->load()==15.5);
    CHECK(restored.selectedPitches()==savedPitches);
    CHECK(restored.lockedPitches()==1);
    CHECK(restored.parameters.getRawParameterValue("run")->load()==0);
    midi.clear(); restored.processBlock(audio,midi); CHECK(!restored.running.load());
    auto unsupported = juce::AudioProcessor::getXmlFromBinary(state.getData(), (int) state.getSize());
    unsupported->setAttribute("version", 12);
    unsupported->setAttribute("program", 3);
    auto renameParameter=[&](const char* current,const char* legacy,double value) {
        auto* parameter=unsupported->getChildByAttribute("id",current);
        parameter->setAttribute("id",legacy);
        parameter->setAttribute("value",value);
    };
    renameParameter("velocityBase","velocityMin",73);
    renameParameter("velocityVariation","velocityMax",42);
    renameParameter("lfo2_valueBase","lfo2_valueMin",66);
    renameParameter("lfo2_valueVariation","lfo2_valueMax",127);
    juce::AudioProcessor::copyXmlToBinary(*unsupported, state);
    restored.setStateInformation(state.getData(), (int) state.getSize());
    CHECK(restored.getProgramName(restored.getCurrentProgram())=="Texture");
    CHECK(restored.parameters.getRawParameterValue("lfo2_enabled")->load()==1);
    CHECK(restored.parameters.getRawParameterValue("velocityBase")->load()==57.5);
    CHECK(restored.parameters.getRawParameterValue("velocityVariation")->load()==15.5);
    CHECK(restored.parameters.getRawParameterValue("lfo2_valueBase")->load()==96.5);
    CHECK(restored.parameters.getRawParameterValue("lfo2_valueVariation")->load()==30.5);
    unsupported->setAttribute("version", 11);
    juce::AudioProcessor::copyXmlToBinary(*unsupported, state);
    set(restored, "root", 5);
    restored.setStateInformation(state.getData(), (int) state.getSize());
    CHECK(restored.selectedRoot() == 5);
    // Pass-through includes non-note messages; disabled mode removes input.
    midi.addEvent(juce::MidiMessage::pitchWheel(3,10000),34); restored.processBlock(audio,midi);
    CHECK(midi.getNumEvents()==1); CHECK((*midi.begin()).samplePosition==34);
    set(restored,"passThrough",0); restored.processBlock(audio,midi); CHECK(midi.isEmpty());
    set(restored,"passThrough",1);
    midi.addEvent(juce::MidiMessage::noteOn(4,70,(juce::uint8)90),0); restored.processBlock(audio,midi);
    set(restored,"passThrough",0); midi.clear();
    midi.addEvent(juce::MidiMessage::noteOff(4,70),9); restored.processBlock(audio,midi);
    CHECK(midi.getNumEvents()==1 && (*midi.begin()).getMessage().isNoteOff());
    auto checkFilters=[&](bool notes,bool cc) {
        set(restored,"passThrough",notes ? 1.f : 0.f);
        set(restored,"ccPassThrough",cc ? 1.f : 0.f);
        midi.clear();
        midi.addEvent(juce::MidiMessage::noteOn(3,66,(juce::uint8)90),0);
        midi.addEvent(juce::MidiMessage::controllerEvent(3,1,100),1);
        midi.addEvent(juce::MidiMessage::noteOff(3,66),2);
        restored.processBlock(audio,midi);
        CHECK(midi.getNumEvents()==(notes ? 2 : 0)+(cc ? 1 : 0));
        for (auto event:midi) CHECK(event.getMessage().isController() ? cc : notes);
    };
    checkFilters(false,true);
    checkFilters(true,false);
    checkFilters(false,false);
    checkFilters(true,true);
    midi.clear();
    set(restored,"passThrough",0);
    set(restored,"ccPassThrough",0);
    for (bool renderWhileStopped : {false,true}) {
        GenerativePadProcessor fading;
        Playhead transport;
        fading.setPlayHead(&transport);
        fading.prepareToPlay(1000,128);
        set(fading,"fadeIn",.4f);
        auto expression=[&] {
            midi.clear();
            fading.processBlock(audio,midi);
            int level=-1;
            for (const auto event:midi) {
                const auto message=event.getMessage();
                if (message.isControllerOfType(11)) level=message.getControllerValue();
            }
            return level;
        };
        const int beforeStop=expression();
        CHECK(beforeStop>0 && beforeStop<127);
        transport.playing=false;
        if (renderWhileStopped) {
            CHECK(expression()==-1 && !fading.running.load());
            CHECK(expression()==-1);
        }
        fading.releaseResources();
        fading.prepareToPlay(1000,128);
        transport.playing=true;
        transport.sample=128;
        const int afterResume=expression();
        CHECK(afterResume==beforeStop && fading.running.load());
        bool restoredExpression=false, heardNote=false;
        for (const auto event:midi) {
            auto message=event.getMessage();
            if (message.isControllerOfType(11)) {
                CHECK(message.getControllerValue()>=0 && message.getControllerValue()<=beforeStop);
                if (!restoredExpression) {
                    CHECK(event.samplePosition==0 && message.getControllerValue()==0);
                    restoredExpression=true;
                }
            }
            if (message.isNoteOn()) {
                CHECK(restoredExpression);
                heardNote=true;
            }
        }
        CHECK(restoredExpression && heardNote);
        midi.clear();
    }
    // Transport and discontinuities, absence of playhead info, bypass and lifecycle flush.
    Playhead playhead; restored.setPlayHead(&playhead); set(restored,"mode",0);
    restored.processBlock(audio,midi); CHECK(restored.running.load());
    midi.clear(); playhead.sample=100000; restored.processBlock(audio,midi);
    bool sawOff=false; for (auto m:midi) sawOff|=m.getMessage().isNoteOff(); CHECK(sawOff);
    // A seek across the signed sample range still releases the previous notes.
    playhead.sample=std::numeric_limits<int64_t>::min();
    midi.clear(); restored.processBlock(audio,midi);
    playhead.sample+=audio.getNumSamples();
    midi.clear(); restored.processBlock(audio,midi);
    for (auto event:midi) CHECK(!event.getMessage().isNoteOff());
    playhead.sample=std::numeric_limits<int64_t>::max();
    midi.clear(); restored.processBlock(audio,midi);
    sawOff=false; for (auto m:midi) sawOff|=m.getMessage().isNoteOff(); CHECK(sawOff);
    midi.clear(); playhead.playing=false; restored.processBlock(audio,midi); CHECK(!restored.running.load());
    playhead.playing=true; restored.processBlock(audio,midi); CHECK(restored.running.load());
    midi.clear(); restored.processBlockBypassed(audio,midi); CHECK(!restored.running.load());
    restored.processBlock(audio,midi); restored.releaseResources();
    midi.clear(); playhead.playing=false; restored.prepareToPlay(2000,128); restored.processBlock(audio,midi);
    sawOff=false; for (auto m:midi) sawOff|=m.getMessage().isNoteOff(); CHECK(sawOff);
    // Missing host positions don't reset manual generation each block.
    set(restored,"mode",1); set(restored,"run",1); playhead.available=false;
    midi.clear(); restored.processBlock(audio,midi); CHECK(restored.running.load());
    midi.clear(); restored.processBlock(audio,midi);
    for (auto event:midi) CHECK(!event.getMessage().isNoteOn());
    GenerativePadProcessor presets;
    CHECK(presets.getProgramName(0)=="Silent");
    presets.setCurrentProgram(0);
    presets.prepareToPlay(1000,128);
    set(presets,"mode",1);
    set(presets,"run",1);
    midi.clear(); presets.processBlock(audio,midi);
    CHECK(midi.isEmpty());
    for (int root=0;root<12;++root) {
        set(presets,"root",(float)root);
        CHECK(presets.selectedPitches()==0 && presets.lockedPitches()==0);
    }
    set(presets,"root",2);
    presets.setCurrentProgram(3);
    CHECK(presets.selectedPitches()==((uint64_t{1}<<14)|(uint64_t{1}<<21)));
    CHECK(presets.lockedPitches()==presets.selectedPitches());
    set(presets,"root",4);
    CHECK(presets.lockedPitches()==((uint64_t{1}<<16)|(uint64_t{1}<<23)));
    presets.setCurrentProgram(4);
    CHECK(presets.lockedPitches()==0);
    CHECK((int)presets.parameters.getRawParameterValue("densityBase")->load()==3);
    CHECK((int)presets.parameters.getRawParameterValue("densityVariation")->load()==1);
    for (int program=4;program<presets.getNumPrograms();++program) {
        presets.setCurrentProgram(program);
        const bool minor=program>=8;
        const int major=minor ? program-4 : program;
        for (int root=0;root<12;++root) {
            set(presets,"root",(float)root);
            const auto selected=presets.selectedPitches();
            for (int note=generative::firstPitch;note<generative::endPitch;++note) {
                const bool inWindow=major==4 ? note>=60 && note<=71 : major==5 ? note>=54 && note<=77 : note>=67 && note<=83;
                const bool expected=inWindow && generative::ScaleEngine::contains(note,root,minor ? 1 : 0);
                CHECK(((selected>>(note-generative::firstPitch))&1u)==(uint64_t)expected);
            }
        }
    }
    CHECK(presets.getNumPrograms()==12);
    GenerativePadProcessor copied;
    set(copied,"root",5);
    for (int note=generative::firstPitch;note<generative::endPitch;++note)
        if ((copied.selectedPitches()>>(note-generative::firstPitch))&1u) copied.togglePitch(note);
    for (int note:{36,60,95}) copied.togglePitch(note);
    copied.toggleLock(36);
    copied.toggleLock(60);
    copied.copyRootMapToAll();
    CHECK(copied.selectedRoot()==5);
    for (int root=0;root<12;++root) {
        set(copied,"root",(float)root);
        const int shift=root-5;
        const auto middle=uint64_t{1}<<(24+shift);
        const auto low=shift>=0 ? uint64_t{1}<<shift : 0;
        const auto high=shift<=0 ? uint64_t{1}<<(59+shift) : 0;
        CHECK(copied.selectedPitches()==(low|middle|high));
        CHECK(copied.lockedPitches()==(low|middle));
    }
    set(presets,"root",11);
    presets.togglePitch(95);
    presets.toggleLock(95);
    presets.getStateInformation(state);
    GenerativePadProcessor upper;
    upper.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(upper.selectedPitches()==presets.selectedPitches());
    CHECK(upper.lockedPitches()==(uint64_t{1}<<59));
    presets.setCurrentProgram(4);
    set(presets,"root",2);
    const auto dDefault=presets.selectedPitches();
    presets.togglePitch(95);
    presets.toggleLock(95);
    const auto editedD=presets.selectedPitches();
    CHECK(editedD==(dDefault | (uint64_t{1}<<59)));
    set(presets,"root",7);
    CHECK(presets.lockedPitches()==0);
    CHECK((presets.selectedPitches() & (uint64_t{1}<<59))==0);
    const auto gDefault=presets.selectedPitches();
    for (int note=generative::firstPitch;note<generative::endPitch;++note)
        if (gDefault & (uint64_t{1}<<(note-generative::firstPitch))) presets.togglePitch(note);
    CHECK(presets.selectedPitches()==0);
    set(presets,"root",2);
    CHECK(presets.selectedPitches()==editedD && presets.lockedPitches()==(uint64_t{1}<<59));
    presets.getStateInformation(state);
    upper.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(upper.selectedPitches()==editedD && upper.lockedPitches()==(uint64_t{1}<<59));
    set(upper,"root",7);
    CHECK(upper.selectedPitches()==0 && upper.lockedPitches()==0);
    upper.setCurrentProgram(4);
    CHECK(upper.selectedPitches()==gDefault);
    set(upper,"root",2);
    CHECK(upper.selectedPitches()==dDefault && upper.lockedPitches()==0);
    // MainStage-style On/Off button input latches the new tonic on the next block.
    GenerativePadProcessor mapped;
    mapped.prepareToPlay(1000,128);
    mapped.setCurrentProgram(1);
    set(mapped,"mode",1);
    set(mapped,"run",1);
    midi.clear(); mapped.processBlock(audio,midi);
    set(mapped,"key_g",1);
    set(mapped,"key_g",0);
    CHECK(mapped.selectedRoot()==7);
    midi.clear(); mapped.processBlock(audio,midi);
    bool releasedD=false, startedG=false;
    for (auto event:midi) {
        auto message=event.getMessage();
        releasedD|=message.isNoteOff() && message.getNoteNumber()==50;
        startedG|=message.isNoteOn() && message.getNoteNumber()==55;
    }
    CHECK(releasedD && startedG);
    mapped.getStateInformation(state);
    GenerativePadProcessor mappingRestored;
    mappingRestored.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(mappingRestored.selectedRoot()==7);
    CHECK(mappingRestored.parameters.getParameter("key_g")->getValue()>.5f);
    CHECK(mappingRestored.parameters.getParameter("key_d")->getValue()<.5f);
    mappingRestored.requestRoot(0);
    CHECK(mappingRestored.selectedRoot()==0);
    CHECK(mappingRestored.parameters.getParameter("key_c")->getValue()>.5f);
    CHECK(mappingRestored.parameters.getParameter("key_g")->getValue()<.5f);
    GenerativePadProcessor tonic;
    tonic.prepareToPlay(1000,128);
    tonic.setCurrentProgram(1);
    set(tonic,"mode",1);
    set(tonic,"run",1);
    set(tonic,"tonicFromMidi",1);
    set(tonic,"tonicChannel",16);
    set(tonic,"tonicOctave",6); // MIDI 60–71, C4.
    set(tonic,"passThrough",0);
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(1,64,(juce::uint8)100),7);
    midi.addEvent(juce::MidiMessage::noteOn(16,53,(juce::uint8)100),14);
    midi.addEvent(juce::MidiMessage::noteOn(16,67,(juce::uint8)100),44);
    tonic.processBlock(audio,midi);
    CHECK(tonic.selectedRoot()==7);
    bool oldOff=false,newOn=false;
    for (auto event:midi) {
        const auto message=event.getMessage();
        CHECK(message.getChannel()!=16);
        if (message.isNoteOff() && message.getNoteNumber()==50) oldOff=event.samplePosition==44;
        if (message.isNoteOn() && message.getNoteNumber()==55) newOn=event.samplePosition==44;
    }
    CHECK(oldOff && newOn);
    set(tonic,"passThrough",1);
    set(tonic,"tonicFromMidi",0);
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOff(16,67),0);
    tonic.processBlock(audio,midi);
    for (auto event:midi) CHECK(event.getMessage().getChannel()!=16);
    CHECK(tonic.selectedRoot()==7);
    set(tonic,"tonicFromMidi",1);
    set(tonic,"consumeTonic",0);
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(16,61,(juce::uint8)100),3);
    midi.addEvent(juce::MidiMessage::noteOff(16,61),4);
    tonic.processBlock(audio,midi);
    CHECK(tonic.selectedRoot()==1);
    int triggerEvents=0;
    for (auto event:midi) triggerEvents+=event.getMessage().getChannel()==16;
    CHECK(triggerEvents==2);
    // MIDI root changes reach host mappings even without an editor open.
    set(tonic,"root",4);
    auto* rootParameter=tonic.parameters.getParameter("root");
    RootFeedback feedback;
    rootParameter->addListener(&feedback);
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(16,62,(juce::uint8)100),0);
    tonic.processBlock(audio,midi);
    CHECK(tonic.selectedRoot()==2 && feedback.events.empty());
    for (int attempt=0;attempt<25 && feedback.events.empty();++attempt) {
        juce::Thread::sleep(20);
        juce::Timer::callPendingTimersSynchronously();
    }
    CHECK((feedback.events==std::vector<char>{'B','V','E'}));
    CHECK(rootParameter->convertFrom0to1(feedback.value)==2);
    rootParameter->removeListener(&feedback);
    // Editor controls and rendering lifecycle; save a preview for visual inspection.
    set(restored,"mode",1); set(restored,"run",1);
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(restored.createEditor());
    CHECK(editor->getWidth()==800); CHECK(editor->getHeight()==524);
    auto* transport=dynamic_cast<juce::Button*>(editor->findChildWithID("playStop"));
    CHECK(transport && transport->isEnabled());
    transport->setToggleState(false,juce::sendNotificationSync);
    CHECK(restored.parameters.getRawParameterValue("run")->load()==0.f);
    transport->setToggleState(true,juce::sendNotificationSync);
    CHECK(restored.parameters.getRawParameterValue("run")->load()==1.f);
    auto preview=editor->createComponentSnapshot(editor->getLocalBounds());
    auto output=juce::File::getCurrentWorkingDirectory().getChildFile("GenerativePadUI.png").createOutputStream();
    if (output && output->setPosition(0) && output->truncate().wasOk())
        juce::PNGImageFormat().writeImageToStream(preview,*output);
    for (auto* child:editor->getChildren()) if (auto* tabs=dynamic_cast<juce::TabbedComponent*>(child)) {
        CHECK(tabs->getTabNames()[0]=="Performance");
        tabs->setCurrentTabIndex(1);
        auto lfoPreview=editor->createComponentSnapshot(editor->getLocalBounds());
        auto lfoOutput=juce::File::getCurrentWorkingDirectory().getChildFile("GenerativePadLFO.png").createOutputStream();
        if (lfoOutput && lfoOutput->setPosition(0) && lfoOutput->truncate().wasOk())
            juce::PNGImageFormat().writeImageToStream(lfoPreview,*lfoOutput);
        tabs->setCurrentTabIndex(2);
        auto globalPreview=editor->createComponentSnapshot(editor->getLocalBounds());
        auto globalOutput=juce::File::getCurrentWorkingDirectory().getChildFile("GenerativePadGlobalUI.png").createOutputStream();
        if (globalOutput && globalOutput->setPosition(0) && globalOutput->truncate().wasOk())
            juce::PNGImageFormat().writeImageToStream(globalPreview,*globalOutput);
    }
    std::puts("Generative Pad processor tests passed: manual/transport, collision ordering, pass-through, restore, jump/bypass/rate flush, missing position, editor");
}
