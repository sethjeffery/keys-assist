// SPDX-License-Identifier: AGPL-3.0-only
#include <CoreFoundation/CoreFoundation.h>
#include "ArrangerProcessor.h"
#include "../../Source/Shared/EditorComponents.h"
#include <cstdio>
#include <cstdlib>
#include <thread>
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"FAILED %d: %s\n",__LINE__,#x);std::exit(1);} }while(false)
struct Head:juce::AudioPlayHead {
    double beat=0,tempo=120; juce::Optional<double> downbeat; bool play=true,hasMeter=true; int num=4,den=4;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p;p.setIsPlaying(play);p.setBpm(tempo);p.setPpqPosition(beat);p.setPpqPositionOfLastBarStart(downbeat);if(hasMeter)p.setTimeSignature(TimeSignature{num,den});return p; }
};
struct Fixture {
    ArrangerProcessor p;Head h;juce::MidiBuffer midi;int sample=0;
    Fixture(){p.setPlayHead(&h);p.prepareToPlay(48000,512);midi.ensureSize(65536);auto s=p.song();s.count=3;for(int i=0;i<3;++i){s.sections[(size_t)i].trigger=36+i;s.sections[(size_t)i].count=1;s.sections[(size_t)i].notes[0]={60+i,100,0,4800};}p.update(s);}
    void block(int size=128){juce::AudioBuffer<float>a(0,size);p.processBlock(a,midi);h.beat+=size*h.tempo/(60*48000);sample+=size;}
};
static void testAudition(){
    Fixture f;f.h.play=false;auto s=f.p.song();s.passNotes=false;s.offsetMs=300;s.channel=4;s.transpose=12;f.p.update(s);
    f.p.auditionNote(60,37);f.block();CHECK(f.midi.getNumEvents()==1);auto on=(*f.midi.begin()).getMessage();CHECK(on.isNoteOn() && on.getNoteNumber()==72 && on.getChannel()==4 && on.getVelocity()==37);
    f.midi.clear();f.block();CHECK(f.midi.isEmpty());
    f.p.auditionNote(62,100);f.midi.clear();f.block();CHECK(f.midi.getNumEvents()==2);CHECK((*f.midi.begin()).getMessage().isNoteOff());
    f.p.stopAudition();f.midi.clear();f.block();CHECK(f.midi.getNumEvents()==1 && (*f.midi.begin()).getMessage().isNoteOff());
    f.p.auditionNote(127,90);f.midi.clear();f.block();CHECK(f.midi.isEmpty());
    f.p.auditionNote(60,80);f.midi.clear();f.block();s.channel=5;f.p.update(s);f.midi.clear();f.block();int oldOff=0,newOn=0;for(auto e:f.midi){oldOff+=e.getMessage().isNoteOff() && e.getMessage().getChannel()==4;newOn+=e.getMessage().isNoteOn() && e.getMessage().getChannel()==5;}CHECK(oldOff==1 && newOn==1);
    f.midi.clear();juce::AudioBuffer<float> buffer(0,128);f.p.processBlockBypassed(buffer,f.midi);CHECK(f.midi.getNumEvents()==1 && (*f.midi.begin()).getMessage().isNoteOff());
    f.p.stopAudition();f.midi.clear();f.block();
    // Even a complete click between callbacks produces a short note and an automatic note-off.
    f.p.auditionNote(61,55);f.p.releaseAuditionNote();f.midi.clear();f.block();CHECK(f.midi.getNumEvents()==1 && (*f.midi.begin()).getMessage().isNoteOn());int quickOff=0;for(int i=0;i<30;++i){f.midi.clear();f.block();for(auto event:f.midi)quickOff+=event.getMessage().isNoteOff();}CHECK(quickOff==1);
    // An audition owns a colliding pattern pitch until released, then restores the held pattern note.
    s.offsetMs=0;s.channel=1;s.transpose=0;f.p.update(s);f.h.play=true;f.h.beat=0;f.midi.clear();f.block();f.p.auditionNote(60,45);f.midi.clear();f.block();CHECK(f.midi.getNumEvents()==2);
    f.p.stopAudition();f.midi.clear();f.block();CHECK(f.midi.getNumEvents()==2);auto it=f.midi.begin();CHECK((*it).getMessage().isNoteOff());++it;CHECK((*it).getMessage().isNoteOn() && (*it).getMessage().getVelocity()==100);
    f.h.play=false;f.midi.clear();f.block();f.p.auditionNote(61,70);f.midi.clear();f.block();f.p.releaseResources();f.midi.clear();f.block();CHECK(f.midi.getNumEvents()==1 && (*f.midi.begin()).getMessage().isNoteOff());
}
static void testFadeIn(){
    for(bool automated:{false,true}){
        Fixture f;
        auto s=f.p.song();
        s.fadeIn=.2;
        if(automated){
            auto& section=s.sections[0];
            section.laneCount=1;
            section.lanes[0].nodeCount=1;
            section.lanes[0].nodes[0]={0,80};
        }
        f.p.update(s);
        juce::MemoryBlock state;
        f.p.getStateInformation(state);
        f.p.setStateInformation(state.getData(),(int)state.getSize());
        CHECK(std::abs(f.p.song().fadeIn-.2)<.0001);
        const int full=automated ? 80 : 127;
        auto run=[&](int frames,int finalLevel){
            f.midi.clear();f.block(frames);
            const auto first=*f.midi.begin();
            CHECK(first.samplePosition==0 && first.getMessage().isControllerOfType(11));
            CHECK(first.getMessage().getControllerValue()==0);
            int last=-1;
            for(auto event:f.midi)if(event.getMessage().isControllerOfType(11))last=event.getMessage().getControllerValue();
            CHECK(last==finalLevel);
        };
        run(4800,(int)std::lround(full*.375));
        f.h.play=false;f.midi.clear();f.block();
        CHECK(f.p.currentSectionIndex()==0);
        for(auto event:f.midi) CHECK(!event.getMessage().isControllerOfType(11));
        f.midi.clear();f.block();CHECK(f.midi.isEmpty());

        f.h.play=true;f.h.beat=0;
        run(9601,full);
    }
}
static void testMapping(){
    Fixture f;CHECK(f.p.getParameters().size()==27);
    auto find=[&](const char* id)->juce::AudioProcessorParameter*{for(auto* p:f.p.getParameters())if(auto* named=dynamic_cast<juce::AudioProcessorParameterWithID*>(p))if(named->paramID==id)return p;CHECK(false);return nullptr;};
    auto set=[&](const char* id,float value){auto* p=f.p.parameters.getParameter(id);CHECK(p);p->setValueNotifyingHost(p->convertTo0to1(value));};
    auto* current=find("currentSection");
    CHECK(current->isMetaParameter() && current->isAutomatable());
    CHECK(current->getCurrentValueAsText()=="Verse 1");
    CHECK(current->isDiscrete() && !current->isBoolean() && current->getNumSteps()==12);
    CHECK(current->getAllValueStrings()[3]=="Verse 1" && current->getAllValueStrings()[5]=="Verse 2");
    CHECK(current->getValue()==current->getDefaultValue());
    auto* select=find("section2Select");auto* active=find("section2Active");
    CHECK(select->isMetaParameter() && active->getCategory()==juce::AudioProcessorParameter::otherMeter);
    f.block();CHECK(find("section1Active")->getValue()==1 && active->getValue()==0);
    CHECK(current->getCurrentValueAsText()=="Verse 1");
    set("transition",3);current->setValueNotifyingHost(current->getValueForText("Verse 2"));
    f.midi.clear();f.block();CHECK(f.p.queued.load()==1 && select->getValue()==1 && active->getValue()==0);
    CHECK(current->getCurrentValueAsText()=="Verse 1");
    // A button release leaves the queued request intact; actual playback feedback waits for the boundary.
    select->setValueNotifyingHost(0);while(f.h.beat<4.01){f.midi.clear();f.block();}CHECK(active->getValue()==1 && find("section1Active")->getValue()==0);
    CHECK(current->getCurrentValueAsText()=="Verse 2");
    current->setValueNotifyingHost(0);CHECK(current->getCurrentValueAsText()=="Verse 2");
    current->setValueNotifyingHost(1);CHECK(f.p.requested.load()==-1);
    active->setValueNotifyingHost(0);CHECK(active->getValue()==1 && f.p.requested.load()==-1);
    set("transition",1);select->setValueNotifyingHost(1);f.block();CHECK(f.p.playing.load()==1 && f.p.queued.load()==-1);
    find("section8Select")->setValueNotifyingHost(1);CHECK(f.p.requested.load()==-1 && find("section8Select")->getValue()==0);
    set("channel",7);set("transpose",12);set("tempo",99);set("passNotes",0);set("passCC",0);
    f.midi.clear();f.block();bool routed=false;for(auto event:f.midi)routed|=event.getMessage().isNoteOn() && event.getMessage().getNoteNumber()==73 && event.getMessage().getChannel()==7;CHECK(routed);set("offset",25);
    auto song=f.p.song();CHECK(song.channel==7 && song.transpose==12 && song.offsetMs==25 && song.tempo==99 && !song.passNotes && !song.passCC);
    // A section edit from a stale editor snapshot must not undo host automation.
    auto stale=song;set("channel",8);stale.sections[0].bars=3;f.p.update(stale,false);CHECK(f.p.song().channel==8);
    song.channel=9;
    std::snprintf(song.sections[1].name.data(),song.sections[1].name.size(),"%s","Bridge");
    f.p.update(song);
    CHECK(f.p.parameters.getRawParameterValue("channel")->load()==9);
    CHECK(current->getAllValueStrings()[5]=="Bridge" && current->getCurrentValueAsText()=="Bridge");
    juce::MemoryBlock state;f.p.getStateInformation(state);ArrangerProcessor restored;restored.setStateInformation(state.getData(),(int)state.getSize());auto saved=restored.song();CHECK(saved.channel==9 && saved.transpose==12 && saved.offsetMs==25 && saved.tempo==99 && saved.transition==1 && !saved.passNotes && !saved.passCC);
    // Host and manual transport both drive feedback; transient run state is never restored.
    f.h.play=false;f.block();CHECK(active->getValue()==0 && current->getCurrentValueAsText()=="Bridge");
    current->setValueNotifyingHost(current->getValueForText("Verse 1"));f.block();
    CHECK(current->getCurrentValueAsText()=="Verse 1");
    song.sections[0].enabled=false;f.p.update(song,false);
    CHECK(current->getCurrentValueAsText()=="Bridge" && current->getAllValueStrings()[3]=="Bridge");
    current->setValueNotifyingHost(current->getValueForText("Bridge"));f.block();
    set("clock",1);set("run",1);f.block();CHECK(f.p.running.load() && active->getValue()==1);
    f.p.getStateInformation(state);restored.setStateInformation(state.getData(),(int)state.getSize());CHECK(restored.song().manual && !restored.song().run);
}
int main(){
    juce::ScopedJuceInitialiser_GUI init;testAudition();testMapping();testFadeIn();
    // Independent instances switch at the same absolute host sample despite different block sizes and lengths.
    for(int size:{128,512}){Fixture f;auto s=f.p.song();s.transition=3;s.sections[0].bars=size==128?4:8;f.p.update(s);int switched=-1;while(f.sample<110000){f.midi.clear();if(f.sample<=60000 && f.sample+size>60000)f.midi.addEvent(juce::MidiMessage::noteOn(16,37,(juce::uint8)100),60000-f.sample);int start=f.sample;f.block(size);for(auto e:f.midi)if(e.getMessage().isNoteOn() && e.getMessage().getNoteNumber()==61)switched=start+e.samplePosition;}CHECK(switched==96000);}
    // Early live switch retains current beat and starts only notes that are still sounding.
    Fixture early;early.block();early.h.beat=1;early.p.request(1);early.midi.clear();early.block();CHECK(early.p.playing.load()==1);CHECK(early.p.position.load()>1 && early.p.position.load()<1.01);
    Fixture queued;while(queued.h.beat<2.5){queued.midi.clear();queued.block();}queued.p.request(1);queued.midi.clear();queued.block();CHECK(queued.p.queued.load()==1);queued.p.request(2);queued.midi.clear();queued.block();CHECK(queued.p.queued.load()==2);
    queued.h.beat=4;queued.midi.clear();queued.block();CHECK(queued.p.playing.load()==0); // discontinuity clears the queue
    Fixture cancelled;while(cancelled.h.beat<2.5){cancelled.midi.clear();cancelled.block();}cancelled.p.request(1);cancelled.midi.clear();cancelled.block();CHECK(cancelled.p.queued.load()==1);cancelled.p.request(-2);cancelled.midi.clear();cancelled.block();CHECK(cancelled.p.queued.load()==-1 && cancelled.p.playing.load()==0);
    // Boundary-accurate engine tests including replacement, restarts, meter, and auto-next.
    arranger::Song song;song.count=3;song.transition=3;song.sections[0].bars=8;
    arranger::Engine e;e.running=true;auto discard=[](int,bool,int,int,int){};
    e.select(1,3.99,4,1,song,0,discard);CHECK(e.boundary==4);e.select(2,3.999,4,1,song,0,discard);e.step(4,4,song,0,discard);CHECK(e.active==2 && e.origin==4);
    e.select(2,4,4,1,song,0,discard);CHECK(e.boundary==8);e.step(8,4,song,0,discard);CHECK(e.origin==8);
    e.select(1,2.9,3,1,song,0,discard);CHECK(e.boundary==3);
    song.sections[0].bars=1;song.sections[0].next=1;e.active=0;e.origin=0;e.queued=-1;e.step(4,4,song,0,discard);CHECK(e.active==1);
    // Stop releases generated notes only; pass-through and trigger note-offs stay correct.
    Fixture stop;stop.block();stop.h.play=false;stop.midi.clear();stop.block();int off=0;for(auto m:stop.midi){CHECK(!m.getMessage().isNoteOn());off+=m.getMessage().isNoteOff();}CHECK(off==1);
    stop.midi.clear();stop.block();CHECK(stop.midi.isEmpty());
    auto s=stop.p.song();s.passNotes=false;s.passCC=false;stop.p.update(s);stop.midi.addEvent(juce::MidiMessage::noteOn(2,75,(juce::uint8)90),2);stop.midi.addEvent(juce::MidiMessage::controllerEvent(2,11,55),4);stop.midi.addEvent(juce::MidiMessage::pitchWheel(2,9000),5);stop.block();CHECK(stop.midi.getNumEvents()==1);
    // CC interpolation loops across endpoints, state restores every note and node, manual run stays stopped.
    auto& section=s.sections[1];section.laneCount=1;section.lanes[0].nodeCount=2;section.lanes[0].nodes[0]={0,0};section.lanes[0].nodes[1]={1920,127};s.offsetMs=-250;s.manual=true;s.run=true;s.grid=160;stop.p.update(s);
    e.origin=0;CHECK(e.controller(1,4,section.bars,section.lanes[0])==64);CHECK(e.controller(3,4,section.bars,section.lanes[0])==64);
    arranger::Section curveEdges;
    CHECK(e.controller(0,4,curveEdges.bars,curveEdges.lanes[0])==-1);
    curveEdges.lanes[0].nodeCount=3;
    curveEdges.lanes[0].nodes[0]={960,32};
    curveEdges.lanes[0].nodes[1]={2880,96};
    curveEdges.lanes[0].nodes[2]={3840,127};
    CHECK(e.controller(0,4,curveEdges.bars,curveEdges.lanes[0])==64);
    CHECK(e.controller(1,4,curveEdges.bars,curveEdges.lanes[0])==32);
    CHECK(e.controller(3,4,curveEdges.bars,curveEdges.lanes[0])==96);
    CHECK(e.controller(4,4,curveEdges.bars,curveEdges.lanes[0])==64);
    CHECK(e.controller(1.5,2,curveEdges.bars,curveEdges.lanes[0])==32);
    CHECK(e.controller(0,1,curveEdges.bars,curveEdges.lanes[0])==-1);
    CHECK(e.controller(1,5,curveEdges.bars,curveEdges.lanes[0])==32);
    CHECK(e.controller(4,5,curveEdges.bars,curveEdges.lanes[0])==127);

    Fixture ccEdit;
    auto ccSong=ccEdit.p.song();
    ccSong.sections[0].lanes[0].nodeCount=1;
    ccSong.sections[0].lanes[0].nodes[0]={0,64};
    const auto countCC=[&](int number) {
        int count=0;
        for(auto event:ccEdit.midi) {
            const auto message=event.getMessage();
            if(message.isController() && message.getControllerNumber()==number && message.getControllerValue()==64)
                ++count;
        }
        return count;
    };
    ccSong.sections[0].laneCount=2;
    ccSong.sections[0].lanes[1].cc=1;
    ccSong.sections[0].lanes[1].nodeCount=1;
    ccSong.sections[0].lanes[1].nodes[0]={0,64};
    ccEdit.p.update(ccSong);ccEdit.block(512);CHECK(countCC(11)==1 && countCC(1)==1);
    ccSong.sections[0].lanes[0].cc=74;
    ccEdit.p.update(ccSong);ccEdit.midi.clear();ccEdit.block(512);CHECK(countCC(74)==1 && countCC(1)==0);
    ccEdit.midi.clear();ccEdit.block(512);CHECK(countCC(74)==0);
    juce::MemoryBlock state;stop.p.getStateInformation(state);ArrangerProcessor restored;restored.setStateInformation(state.getData(),(int)state.getSize());auto r=restored.song();CHECK(r.count==3 && r.offsetMs==-250 && r.grid==160 && !r.run);CHECK(r.sections[1].lanes[0].nodes[1].value==127 && r.sections[1].notes[0].duration==4800);
    // Invalid state values are constrained before publication.
    r.count=100;r.sections[0].count=999;r.sections[0].notes[0].pitch=200;r.offsetMs=999;restored.update(r);r=restored.song();CHECK(r.count==8 && r.sections[0].count==256 && r.sections[0].notes[0].pitch==127 && r.offsetMs==300);
    // Notes crossing loop boundaries and repeated pitches never leave orphaned voices.
    song={};song.sections[0].count=1;song.sections[0].notes[0]={60,100,3600,960};e={};e.running=true;int ons=0,offs=0;
    auto count=[&](int,bool on,int,int,int){if(on)++ons;else ++offs;};
    for(int t=0;t<9000;++t)e.step(t/960.0,4,song,t,count);e.flush(9000,count);CHECK(ons==2 && offs==2);
    // Positive offset delays initial notes; negative offset begins at the advanced pattern phase.
    Fixture delayed;auto d=delayed.p.song();d.offsetMs=300;delayed.p.update(d);delayed.block();for(auto m:delayed.midi)CHECK(!m.getMessage().isNoteOn());
    // Tempo changes remain continuous when PPQ follows the host.
    Fixture tempo;tempo.block();tempo.h.tempo=84;tempo.midi.clear();tempo.block();for(auto m:tempo.midi)CHECK(!m.getMessage().isNoteOff());
    // Publishing edits concurrently never blocks playback or exposes partially written notes.
    Fixture live;std::thread producer([&]{for(int i=0;i<1000;++i){auto edit=live.p.song();edit.sections[0].notes[0].pitch=60+i%12;live.p.update(edit);}});
    for(int i=0;i<1000;++i){live.midi.clear();live.block();for(auto event:live.midi)if(event.getMessage().isNoteOn())CHECK(event.getMessage().getNoteNumber()>=60 && event.getMessage().getNoteNumber()<72);}producer.join();
    // Live decisions agree even when instances entered their current sections at different times.
    for(int den:{4,8})for(double origin:{8.0,16.0})for(double elapsed:{0.0,0.5,1.999,2.0,4.5,8.5,16.5}) {
        song={};song.count=2;const int numerator=den==8?6:4;
        const double meterBeat=4.0/den,bar=numerator*meterBeat;
        e={};e.running=true;e.origin=origin;e.barGridOrigin=16;
        const double beat=16+elapsed*meterBeat;
        const double currentBar=16+std::floor(elapsed/numerator)*bar;
        e.select(1,beat,bar,meterBeat,song,0,discard);
        if(beat-currentBar<2*meterBeat)CHECK(e.active==1 && e.queued==-1 && e.origin==currentBar);
        else {CHECK(e.active==0 && e.queued==1 && e.boundary==currentBar+bar);e.step(e.boundary,bar,song,0,discard);CHECK(e.active==1);}
    }
    // Next beat follows the host's eighth-note grid in 6/8, including a nonzero downbeat.
    Fixture compound;compound.h.num=6;compound.h.den=8;compound.h.downbeat=1.25;compound.h.beat=1.5;
    auto compoundSong=compound.p.song();compoundSong.transition=2;compound.p.update(compoundSong);
    compound.p.request(1);
    int compoundSwitch=-1;
    while(compound.sample<6400){
        compound.midi.clear();const int start=compound.sample;compound.block();
        for(auto event:compound.midi)if(event.getMessage().isNoteOn() && event.getMessage().getNoteNumber()==61)compoundSwitch=start+event.samplePosition;
    }
    CHECK(compoundSwitch==6000);
    // Every transport start begins at pattern beat zero, even at a nonzero or near-boundary host PPQ.
    for(double hostBeat:{0.0,3.99999,5.5,20.0}){Fixture start;start.h.beat=hostBeat;start.block();bool on=false;for(auto event:start.midi)on|=event.samplePosition==0 && event.getMessage().isNoteOn() && event.getMessage().getNoteNumber()==60;CHECK(on && start.p.position.load()<.01);start.h.play=false;start.midi.clear();start.block();start.h.beat=hostBeat+2.25;start.h.play=true;start.midi.clear();start.block();CHECK(start.p.position.load()<.01);}
    // Host meter wins; absent meter always uses 4/4, including older custom fallback state.
    Fixture meter;meter.h.hasMeter=false;meter.block();CHECK(meter.p.numerator.load()==4 && meter.p.denominator.load()==4);meter.h.hasMeter=true;meter.h.num=6;meter.h.den=8;meter.midi.clear();meter.block();CHECK(meter.p.numerator.load()==6 && meter.p.denominator.load()==8);
    // Learn consumes the learning gesture without switching sections, and persists its named-note mapping.
    Fixture learning;learning.h.play=false;auto learnSettings=learning.p.song();learnSettings.passNotes=false;learning.p.update(learnSettings);learning.p.learnSlot.store(2);learning.midi.addEvent(juce::MidiMessage::noteOn(16,75,(juce::uint8)100),3);learning.midi.addEvent(juce::MidiMessage::noteOff(16,75),4);learning.block();for(auto event:learning.midi)CHECK(event.getMessage().getChannel()!=16);CHECK(learning.p.playing.load()==0 && learning.p.learnSlot.load()==-1);learning.p.applyMidiLearn();CHECK(learning.p.song().sections[2].trigger==75);learning.p.getStateInformation(state);ArrangerProcessor learned;learned.setStateInformation(state.getData(),(int)state.getSize());CHECK(learned.song().sections[2].trigger==75);
    // Transpose affects generated notes only and releases the old pitch when changed while held.
    Fixture transposed;auto ts=transposed.p.song();ts.transpose=12;ts.passNotes=true;transposed.p.update(ts);transposed.midi.addEvent(juce::MidiMessage::noteOn(2,55,(juce::uint8)100),10);transposed.block();bool generated=false,liveNote=false;for(auto event:transposed.midi){generated|=event.getMessage().isNoteOn() && event.getMessage().getNoteNumber()==72;liveNote|=event.getMessage().isNoteOn() && event.getMessage().getChannel()==2 && event.getMessage().getNoteNumber()==55;}CHECK(generated && liveNote);ts.transpose=-12;transposed.p.update(ts);transposed.midi.clear();transposed.block();bool oldOff=false,newOn=false;for(auto event:transposed.midi){oldOff|=event.getMessage().isNoteOff() && event.getMessage().getNoteNumber()==72;newOn|=event.getMessage().isNoteOn() && event.getMessage().getNoteNumber()==48;}CHECK(oldOff && newOn);transposed.p.getStateInformation(state);learned.setStateInformation(state.getData(),(int)state.getSize());CHECK(learned.song().transpose==-12);
    // Notes and controllers share the global channel.
    Fixture channels;auto cs=channels.p.song();cs.channel=6;cs.sections[0].laneCount=1;cs.sections[0].lanes[0].nodeCount=1;cs.sections[0].lanes[0].nodes[0]={0,70};channels.p.update(cs);channels.block();bool noteOn=false,ccOn=false;for(auto event:channels.midi){CHECK(event.getMessage().getChannel()==6);noteOn|=event.getMessage().isNoteOn();ccOn|=event.getMessage().isController();}CHECK(noteOn && ccOn);
    cs.channel=9;channels.p.update(cs);channels.midi.clear();channels.block();bool releaseOld=false,startNew=false;for(auto event:channels.midi){releaseOld|=event.getMessage().isNoteOff() && event.getMessage().getChannel()==6;startNew|=event.getMessage().isNoteOn() && event.getMessage().getChannel()==9;}CHECK(releaseOld && startNew);channels.p.getStateInformation(state);learned.setStateInformation(state.getData(),(int)state.getSize());CHECK(learned.song().channel==9);
    // Editor lifecycle and visual snapshot.
    auto previewSong=early.p.song();std::snprintf(previewSong.sections[1].name.data(),48,"Verse");std::snprintf(previewSong.sections[2].name.data(),48,"Chorus");previewSong.sections[0].count=3;previewSong.sections[0].notes[0]={60,1,0,480};previewSong.sections[0].notes[1]={60,127,960,720};previewSong.sections[0].notes[2]={67,64,1920,1440};previewSong.sections[0].laneCount=1;previewSong.sections[0].lanes[0].nodeCount=3;previewSong.sections[0].lanes[0].nodes[0]={0,24};previewSong.sections[0].lanes[0].nodes[1]={1920,110};previewSong.sections[0].lanes[0].nodes[2]={3600,48};restored.update(previewSong);
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(restored.createEditor());CHECK(editor->getWidth()==980);
    juce::Component *piano=nullptr,*curve=nullptr;
    std::vector<juce::Component*> components;
    std::function<void(juce::Component*)> collect=[&](juce::Component* c){components.push_back(c);for(auto* child:c->getChildren())collect(child);};collect(editor.get());
    for(auto* child:components)if(auto* v=dynamic_cast<juce::Viewport*>(child)){if(v->getViewedComponent()->getHeight()==128*14 && v->getWidth()>100)piano=v->getViewedComponent();if(v->getViewedComponent()->getHeight()==164)curve=v->getViewedComponent();}
    CHECK(piano && curve);
    const int barWidth=piano->getWidth()/restored.song().sections[0].bars;
    auto mouse=[&](juce::Component* target,float x,float y){auto time=juce::Time::getCurrentTime();return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),{x,y},juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,target,target,time,{x,y},time,1,false);};
    // Editing the new lane leaves the background lane untouched.
    juce::TextButton *addLane=nullptr,*removeLane=nullptr;
    juce::ComboBox* selectLane=nullptr;
    for(auto* child:components) {
        if(child->getTitle()=="Add CC automation lane")addLane=dynamic_cast<juce::TextButton*>(child);
        if(child->getTitle()=="Remove selected CC automation lane")removeLane=dynamic_cast<juce::TextButton*>(child);
        if(child->getTitle()=="Select CC automation lane")selectLane=dynamic_cast<juce::ComboBox*>(child);
    }
    CHECK(addLane && removeLane && selectLane);
    addLane->onClick();
    auto* popup=juce::Component::getCurrentlyModalComponent();
    auto* ccMenu=popup ? dynamic_cast<juce::ListBox*>(popup->getChildComponent(0)) : nullptr;
    CHECK(ccMenu && restored.song().sections[0].laneCount==1);
    CHECK(ccMenu->keyPressed(juce::KeyPress(juce::KeyPress::downKey)));
    CHECK(ccMenu->keyPressed(juce::KeyPress(juce::KeyPress::downKey)));
    CHECK(ccMenu->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode,.05,false);
    CHECK(selectLane->getSelectedId()==2 && restored.song().sections[0].laneCount==2);
    curve->mouseDown(mouse(curve,250,82));
    auto edited=restored.song();
    CHECK(edited.sections[0].lanes[0].nodeCount==3 && edited.sections[0].lanes[1].nodeCount==1);
    restored.getStateInformation(state);
    ccEdit.p.setStateInformation(state.getData(),(int)state.getSize());
    auto roundTrip=ccEdit.p.song();
    CHECK(roundTrip.sections[0].laneCount==2 && roundTrip.sections[0].lanes[1].cc==1);
    CHECK(roundTrip.sections[0].lanes[1].nodes[0].value==64);
    selectLane->setSelectedId(1,juce::sendNotificationSync);
    CHECK(selectLane->getSelectedId()==1);
    selectLane->setSelectedId(2,juce::sendNotificationSync);
    removeLane->onClick();
    CHECK(selectLane->getSelectedId()==1 && restored.song().sections[0].laneCount==1);
    // Keyboard audition uses the current velocity without transport or MIDI pass-through.
    juce::Component* keyboard=nullptr;juce::Slider* velocityControl=nullptr;
    for(auto* c:components){if(c->getName()=="Piano keyboard")keyboard=c;if(auto* slider=dynamic_cast<juce::Slider*>(c))if(slider->getMinimum()==1 && slider->getMaximum()==127)velocityControl=slider;}CHECK(keyboard && velocityControl);
    restored.prepareToPlay(48000,128);velocityControl->setValue(73,juce::sendNotificationSync);keyboard->mouseDown(mouse(keyboard,20,(127-60)*14+5));juce::AudioBuffer<float> auditionAudio(0,128);juce::MidiBuffer auditionMidi;restored.processBlock(auditionAudio,auditionMidi);CHECK(auditionMidi.getNumEvents()==1 && (*auditionMidi.begin()).getMessage().getVelocity()==73 && (*auditionMidi.begin()).getMessage().getNoteNumber()==60);
    keyboard->mouseUp(mouse(keyboard,20,(127-60)*14+5));auditionMidi.clear();restored.processBlock(auditionAudio,auditionMidi);CHECK(auditionMidi.getNumEvents()==1 && (*auditionMidi.begin()).getMessage().isNoteOff());
    // Rendered velocity spans 50% to 100% opacity.
    auto strip=piano->createComponentSnapshot({0,(127-60)*14,barWidth,14});auto low=strip.getPixelAt(10,5),high=strip.getPixelAt(180,5);auto expectedLow=juce::Colour(0xff202c33).overlaidWith(juce::Colour(0xff43c6b1).withAlpha(.5f));CHECK(std::abs(low.getRed()-expectedLow.getRed())<=1 && std::abs(low.getGreen()-expectedLow.getGreen())<=1 && std::abs(low.getBlue()-expectedLow.getBlue())<=1);CHECK(high==juce::Colour(0xff43c6b1));
    restored.playing.store(0);restored.running.store(true);restored.position.store(.25);
    auto soundingStrip=piano->createComponentSnapshot({0,(127-60)*14,barWidth,14});
    CHECK(soundingStrip.getPixelAt(10,5)==juce::Colour(0xffffcf74));
    CHECK(soundingStrip.getPixelAt(180,5)==juce::Colour(0xff43c6b1));
    restored.running.store(false);
    auto before=restored.song().sections[0].count;piano->mouseDown(mouse(piano,550,(127-69)*14+5));CHECK(restored.song().sections[0].count==before+1 && restored.song().sections[0].notes[(size_t)before].velocity==73);
    auto initialNote=restored.song().sections[0].notes[(size_t)before];piano->mouseDrag(mouse(piano,650,(127-69)*14+5));CHECK(restored.song().sections[0].notes[(size_t)before].duration>initialNote.duration && restored.song().sections[0].notes[(size_t)before].pitch==69 && restored.song().sections[0].notes[(size_t)before].start==initialNote.start);
    auto created=restored.song().sections[0].notes[(size_t)before];float right=(float)((created.start+created.duration)*barWidth/3840.0);
    piano->mouseDown(mouse(piano,right-2,(127-69)*14+5));piano->mouseDrag(mouse(piano,right+85,(127-69)*14+5));CHECK(restored.song().sections[0].notes[(size_t)before].duration>created.duration);
    CHECK(piano->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey)));CHECK(restored.song().sections[0].count==before);
    curve->mouseDown(mouse(curve,250,82));CHECK(restored.song().sections[0].lanes[0].nodeCount==4);CHECK(curve->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey)));CHECK(restored.song().sections[0].lanes[0].nodeCount==3);
    // Pinch scales time; the split redistributes height without resizing the window or pitch rows.
    int width=piano->getWidth();piano->mouseMagnify(mouse(piano,300,100),2);CHECK(piano->getWidth()==width*2);piano->mouseMagnify(mouse(piano,300,100),.5f);CHECK(piano->getWidth()==width);
    juce::Component* divider=nullptr;juce::Viewport* noteView=nullptr;
    for(auto* child:components){if(child->getName()=="Controller height")divider=child;if(auto* v=dynamic_cast<juce::Viewport*>(child))if(v->getViewedComponent()==piano)noteView=v;}
    CHECK(divider && noteView);int height=editor->getHeight(),noteHeight=noteView->getHeight();
    divider->mouseDown(mouse(divider,20,5));divider->mouseDrag(mouse(divider,20,5).withNewPosition(juce::Point<int>{20,65}));CHECK(curve->getHeight()==104 && noteView->getHeight()==noteHeight+60 && piano->getHeight()==128*14 && editor->getHeight()==height);
    curve->mouseDown(mouse(curve,250,52));CHECK(restored.song().sections[0].lanes[0].nodeCount==4);bool middle=false;for(int i=0;i<4;++i)middle|=std::abs(restored.song().sections[0].lanes[0].nodes[(size_t)i].value-64)<=1;CHECK(middle);CHECK(curve->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey)));
    divider->mouseDown(mouse(divider,20,65));divider->mouseDrag(mouse(divider,20,65).withNewPosition(juce::Point<int>{20,5}));CHECK(curve->getHeight()==164 && noteView->getHeight()==noteHeight);
    divider->mouseDown(mouse(divider,20,5));divider->mouseDrag(mouse(divider,20,5).withNewPosition(juce::Point<int>{20,205}));CHECK(curve->getHeight()==64 && editor->getHeight()==height);
    divider->mouseDown(mouse(divider,20,205));divider->mouseDrag(mouse(divider,20,205).withNewPosition(juce::Point<int>{20,-195}));CHECK(curve->getHeight()==264 && noteView->getHeight()==noteHeight-100 && editor->getHeight()==height);
    divider->mouseDown(mouse(divider,20,5));divider->mouseDrag(mouse(divider,20,5).withNewPosition(juce::Point<int>{20,105}));CHECK(curve->getHeight()==164 && noteView->getHeight()==noteHeight);
    auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto output=juce::File::getCurrentWorkingDirectory().getChildFile("ArrangerUI.png").createOutputStream();CHECK(output && output->setPosition(0) && output->truncate().wasOk());CHECK(juce::PNGImageFormat().writeImageToStream(image,*output));
    auto click=[&](const juce::String& text){for(auto* child:components)if(auto* button=dynamic_cast<juce::TextButton*>(child))if(button->getButtonText()==text){button->onClick();return;}CHECK(false);};
    // A rename updates the row and the saved song only when confirmed.
    juce::Label* sectionLabel=nullptr;
    juce::TextButton* sectionRow=nullptr;
    for(auto* child:components){
        if(auto* label=dynamic_cast<juce::Label*>(child);label && label->getText()=="Verse 1")sectionLabel=label;
        if(auto* button=dynamic_cast<juce::TextButton*>(child);button && button->getButtonText()=="Verse 1")sectionRow=button;
    }
    CHECK(sectionLabel && sectionRow);
    auto rename=[&](const juce::String& draft,int key){
        sectionLabel->showEditor();
        auto* field=sectionLabel->getCurrentTextEditor();CHECK(field);
        field->setText(draft,false);
        if(field->onTextChange)field->onTextChange();
        CHECK(sectionRow->getButtonText()=="Verse 1" && juce::String(restored.song().sections[0].name.data())=="Verse 1");
        CHECK(field->keyPressed(juce::KeyPress(key)));
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,.05,false);
        CHECK(!sectionLabel->isBeingEdited());
    };
    rename("Discarded",juce::KeyPress::escapeKey);
    CHECK(sectionLabel->getText()=="Verse 1" && sectionRow->getButtonText()=="Verse 1");
    CHECK(juce::String(restored.song().sections[0].name.data())=="Verse 1");
    rename("Verse",juce::KeyPress::returnKey);
    CHECK(sectionLabel->getText()=="Verse" && sectionRow->getButtonText()=="Verse");
    CHECK(juce::String(restored.song().sections[0].name.data())=="Verse");
    // Arrangement controls are above the notes; quantize is on Arrangements and channel is Global.
    bool quantizeHere=false;for(auto* child:components)if(auto* box=dynamic_cast<juce::ComboBox*>(child))if(box->getText()=="1/16"){quantizeHere=true;CHECK(box->getBottom()<noteView->getY());}CHECK(quantizeHere);
    // A bound Learn button must arm immediately, then capture replacement MIDI while stopped.
    click("Trigger: C2");CHECK(restored.learnSlot.load()==0 && restored.song().sections[0].trigger==36);
    restored.prepareToPlay(48000,128);juce::AudioBuffer<float> midiOnly(0,0);juce::MidiBuffer learnInput;
    learnInput.addEvent(juce::MidiMessage::noteOn(16,75,(juce::uint8)100),3);learnInput.addEvent(juce::MidiMessage::noteOff(16,75),4);
    restored.processBlock(midiOnly,learnInput);CHECK(learnInput.isEmpty());restored.applyMidiLearn();CHECK(restored.song().sections[0].trigger==75 && restored.learnSlot.load()==-1);
    // Reopen to verify the binding is reflected in the editor, and exercise cancel/Escape.
    keyboard->mouseDown(mouse(keyboard,20,(127-60)*14+5));auditionMidi.clear();restored.processBlock(auditionAudio,auditionMidi);CHECK(auditionMidi.getNumEvents()==1 && (*auditionMidi.begin()).getMessage().isNoteOn());
    editor.reset();auditionMidi.clear();restored.processBlock(auditionAudio,auditionMidi);CHECK(auditionMidi.getNumEvents()==1 && (*auditionMidi.begin()).getMessage().isNoteOff());
    editor.reset(restored.createEditor());components.clear();collect(editor.get());
    click("Trigger: D#5");CHECK(restored.learnSlot.load()==0);click("Play a MIDI note...");CHECK(restored.learnSlot.load()==-1 && restored.song().sections[0].trigger==-1);click("MIDI Learn");CHECK(editor->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));CHECK(restored.learnSlot.load()==-1 && restored.song().sections[0].trigger==-1);
    // Dragging reorders stable slots without selecting or queuing another section.
    juce::TextButton *first=nullptr,*last=nullptr,*duplicateButton=nullptr,*overflowButton=nullptr,*addButton=nullptr;
    for(auto* child:components)if(auto* button=dynamic_cast<juce::TextButton*>(child)){
        CHECK(button->getButtonText()!="Clear" && button->getButtonText()!="Delete");
        if(button->getWidth()==190 && (!first || button->getY()<first->getY()))first=button;
        if(button->getButtonText()=="Chorus")last=button;
        if(button->getTitle()=="Duplicate arrangement")duplicateButton=button;
        if(button->getTitle()=="Arrangement actions")overflowButton=button;
        if(button->getTitle()=="Add arrangement")addButton=button;
    }
    CHECK(first && last && duplicateButton && overflowButton && addButton);
    CHECK(addButton->getY()<first->getY() && addButton->getRight()==first->getRight());
    CHECK(overflowButton->getX()>duplicateButton->getRight() && overflowButton->getY()==duplicateButton->getY());
    auto drag=[&](juce::Component* source,juce::Point<int> to){auto down=mouse(source,20,10);source->mouseDown(down);auto end=down.withNewPosition(to);source->mouseDrag(end);source->mouseUp(end);};
    const int firstRowY=first->getY();
    int pending=restored.requested.load();drag(first,{20,last->getBounds().getCentreY()-first->getY()});CHECK(restored.song().order[0]==1 && restored.song().order[1]==2 && restored.song().order[2]==0 && restored.requested.load()==pending);CHECK(restored.song().sections[0].notes[0].pitch==60);
    drag(first,{20,firstRowY+18-first->getY()});CHECK(restored.song().order[0]==0 && restored.song().order[1]==1 && restored.song().order[2]==2);
    drag(first,{500,150});CHECK(restored.song().order[0]==0 && restored.requested.load()==pending);
    drag(first,{20,last->getBounds().getCentreY()-first->getY()});CHECK(restored.song().order[0]==1);
    duplicateButton->onClick();
    const auto duplicated=restored.song();
    CHECK(duplicated.count==4 && duplicated.sections[3].count==duplicated.sections[0].count);
    CHECK(juce::String(duplicated.sections[3].name.data())=="Verse 4");
    addButton->onClick();
    const auto added=restored.song();
    CHECK(added.count==5 && added.sections[4].count==0 && added.sections[4].laneCount==0);
    CHECK(juce::String(added.sections[4].name.data())=="Verse 5");
    juce::TextButton* followPlayback=nullptr;
    juce::Viewport* followView=nullptr;
    juce::Label* editedName=nullptr;
    for(auto* child:components){
        if(child->getTitle()=="Follow Playback")followPlayback=dynamic_cast<juce::TextButton*>(child);
        if(auto* view=dynamic_cast<juce::Viewport*>(child);view && view->getWidth()>100 && view->getViewedComponent()->getHeight()==128*14)followView=view;
        if(auto* label=dynamic_cast<juce::Label*>(child);label && label->getText()=="Verse 5")editedName=label;
    }
    CHECK(followPlayback && followView && editedName);
    auto trackingSong=restored.song();
    trackingSong.sections[2].bars=3;
    restored.update(trackingSong);
    restored.playing.store(2);restored.position.store(6);restored.running.store(true);
    followPlayback->setToggleState(true,juce::dontSendNotification);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode,.08,false);
    CHECK(editedName->getText()=="Chorus" && followView->getViewPositionX()>0);
    CHECK(followPlayback->getToggleState());
    followView->setViewPosition(10,followView->getViewPositionY());
    CHECK(!followPlayback->getToggleState());
    followPlayback->setToggleState(true,juce::dontSendNotification);
    first->onClick();
    CHECK(editedName->getText()=="Verse" && !followPlayback->getToggleState());
    CHECK(restored.requested.load()==pending);
    restored.playing.store(0);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode,.06,false);
    juce::Component* iconTarget=last;
    auto overIcon=mouse(iconTarget,15,13);
    iconTarget->mouseEnter(overIcon);
    auto hoverImage=last->createComponentSnapshot(last->getLocalBounds());
    CHECK(hoverImage.getPixelAt(15,13)==juce::Colour(0xffffcf74));
    iconTarget->mouseDown(overIcon);
    iconTarget->mouseUp(overIcon);
    CHECK(editedName->getText()=="Chorus" && restored.requested.load()==2);
    iconTarget->mouseExit(overIcon);
    restored.running.store(false);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode,.06,false);
    CHECK(last->getTitle().endsWith("available to play") && first->getTitle().endsWith("inactive"));
    restored.getStateInformation(state);ArrangerProcessor ordered;ordered.setStateInformation(state.getData(),(int)state.getSize());CHECK(ordered.song().order[0]==1);
    juce::TabbedComponent* tabs=nullptr;for(auto* child:components)if(auto* tab=dynamic_cast<juce::TabbedComponent*>(child))tabs=tab;CHECK(tabs && tabs->getNumTabs()==2 && tabs->getTabNames()[0]=="Arrangements");tabs->setCurrentTabIndex(1);components.clear();collect(editor.get());bool offsetSlider=false,transposeSlider=false,channelSlider=false;for(auto* child:components)if(auto* slider=dynamic_cast<juce::Slider*>(child)){if(slider->getMinimum()==1 && slider->getMaximum()==16){channelSlider=true;slider->setValue(9,juce::sendNotificationSync);CHECK(restored.song().channel==9);}if(slider->getMinimum()==-300){offsetSlider=true;CHECK(slider->getSliderStyle()==juce::Slider::LinearHorizontal);}if(slider->getMinimum()==-12 && slider->getMaximum()==12)transposeSlider=true;}CHECK(offsetSlider && transposeSlider && channelSlider);
    auto globalImage=editor->createComponentSnapshot(editor->getLocalBounds());auto globalOutput=juce::File::getCurrentWorkingDirectory().getChildFile("ArrangerGlobalUI.png").createOutputStream();CHECK(globalOutput && globalOutput->setPosition(0) && globalOutput->truncate().wasOk());CHECK(juce::PNGImageFormat().writeImageToStream(globalImage,*globalOutput));
    auto* help=dynamic_cast<juce::Button*>(editor->findChildWithID("help"));
    CHECK(help);
    auto checkHelpPage=[&](const char* heading, bool showing) {
        auto* page=dynamic_cast<HelpPage*>(tabs->getCurrentContentComponent());
        CHECK(page);
        for (auto* child:page->getChildren()) {
            if (auto* documentation=dynamic_cast<HelpPanel*>(child)) {
                CHECK(documentation->isVisible()==showing);
                bool found=false;
                for (auto* label:documentation->getChildren()) {
                    CHECK(documentation->getLocalBounds().contains(label->getBounds()));
                    if (auto* text=dynamic_cast<juce::Label*>(label)) found|=text->getText()==heading;
                }
                CHECK(found);
            } else {
                CHECK(child->isVisible()!=showing);
            }
        }
    };
    editor->setSize(880,650);
    help->setToggleState(true,juce::sendNotificationSync);
    checkHelpPage("Playback Mode",true);
    tabs->setCurrentTabIndex(0);
    checkHelpPage("Piano roll",true);
    help->setToggleState(false,juce::sendNotificationSync);
    checkHelpPage("Piano roll",false);
    // Bypass releases generated notes and passes new trigger notes unchanged.
    Fixture bypass;bypass.block();bypass.midi.clear();bypass.midi.addEvent(juce::MidiMessage::noteOn(16,37,(juce::uint8)100),20);juce::AudioBuffer<float> bypassAudio(0,128);bypass.p.processBlockBypassed(bypassAudio,bypass.midi);bool forwardedTrigger=false;for(auto event:bypass.midi)forwardedTrigger|=event.getMessage().isNoteOn() && event.getMessage().getNoteNumber()==37;CHECK(forwardedTrigger && !bypass.p.running.load());
    ArrangerProcessor probe;auto probeSong=probe.song();probeSong.count=2;std::snprintf(probeSong.sections[1].name.data(),probeSong.sections[1].name.size(),"Bridge");probeSong.sections[0].count=1;probeSong.sections[0].notes[0]={60,100,0,480};probeSong.sections[0].laneCount=1;probeSong.sections[0].lanes[0].nodeCount=2;probeSong.sections[0].lanes[0].nodes[0]={0,20};probeSong.sections[0].lanes[0].nodes[1]={1920,100};probe.update(probeSong);juce::MemoryBlock probeState;probe.getStateInformation(probeState);CHECK(juce::File::getCurrentWorkingDirectory().getChildFile("ArrangerProbeState.bin").replaceWithData(probeState.getData(),probeState.getSize()));
    std::puts("Arranger tests passed: global boundaries, 128/512 alignment, early jumps, queue replacement, stop, filtering, CC, state, validation, loops, offset, tempo, UI");
}
