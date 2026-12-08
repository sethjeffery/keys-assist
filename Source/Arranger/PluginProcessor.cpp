// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"
#include "PluginEditor.h"
namespace {
const char* controlIds[]={"channel","transpose","offset","transition","clock","tempo","run","passNotes","passCC"};
class SectionParameter final : public juce::AudioProcessorParameterWithID {
public:
    SectionParameter(ArrangerProcessor& p,int slot,bool feedback)
        :AudioProcessorParameterWithID({"section"+juce::String(slot+1)+(feedback?"Active":"Select"),1},
            "Section "+juce::String(slot+1)+(feedback?" Active":" Select"),
            juce::AudioProcessorParameterWithIDAttributes{}.withMeta(!feedback)
                .withCategory(feedback?otherMeter:genericParameter)),processor(p),section(slot),active(feedback) {}
    float getValue() const override {
        if(!(processor.enabledSections.load() & (1u<<section)))return 0;
        if(active)return processor.running.load() && processor.playing.load()==section ? 1.f:0.f;
        int queued=processor.queued.load();return (queued>=0?queued:processor.playing.load())==section ? 1.f:0.f;
    }
    void setValue(float value) override {
        if(!active && value>=.5f && (processor.enabledSections.load() & (1u<<section)))processor.request(section);
    }
    float getDefaultValue() const override { return 0; }
    int getNumSteps() const override { return 2; }
    bool isDiscrete() const override { return true; }
    bool isBoolean() const override { return true; }
    juce::String getText(float value,int) const override { return value>=.5f?"On":"Off"; }
    float getValueForText(const juce::String& text) const override { return text.equalsIgnoreCase("On") || text.getFloatValue()>=.5f ? 1.f:0.f; }
private:
    ArrangerProcessor& processor;int section;bool active;
};
}
juce::AudioProcessorValueTreeState::ParameterLayout ArrangerProcessor::createParameters() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto integer=[&](const char* id,const char* name,int lo,int hi,int value){layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{id,1},name,lo,hi,value));};
    integer("channel","Output MIDI Channel",1,16,1);integer("transpose","Transpose",-12,12,0);
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"offset",1},"Offset",juce::NormalisableRange<float>{-300,300,1},0,juce::AudioParameterFloatAttributes{}.withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"transition",1},"Transition",juce::StringArray{"Live: early / next bar","Immediate","Next beat","Next bar"},0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"clock",1},"Clock",juce::StringArray{"Host transport","Manual"},0));
    integer("tempo","Manual BPM",20,300,120);
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"run",1},"Manual Run",false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"passNotes",1},"Pass Notes",true));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"passCC",1},"Pass CC",true));
    return layout;
}
void ArrangerProcessor::readParameters(arranger::Song& s) const {
    s.channel=(int)controlValues[0]->load();s.transpose=(int)controlValues[1]->load();
    s.offsetMs=controlValues[2]->load();s.transition=(int)controlValues[3]->load();
    s.manual=controlValues[4]->load()>=.5f;s.tempo=controlValues[5]->load();
    s.run=controlValues[6]->load()>=.5f;s.passNotes=controlValues[7]->load()>=.5f;s.passCC=controlValues[8]->load()>=.5f;
}
void ArrangerProcessor::writeParameters(const arranger::Song& s) {
    const float values[]={(float)s.channel,(float)s.transpose,(float)s.offsetMs,(float)s.transition,s.manual?1.f:0.f,(float)s.tempo,s.run?1.f:0.f,s.passNotes?1.f:0.f,s.passCC?1.f:0.f};
    for(size_t i=0;i<std::size(controlIds);++i){auto* p=parameters.getParameter(controlIds[i]);float value=p->convertTo0to1(values[i]);if(!juce::approximatelyEqual(p->getValue(),value))p->setValueNotifyingHost(value);}
}
void ArrangerProcessor::timerCallback() {
    applyMidiLearn();
    for(size_t i=0;i<sectionParameters.size();++i){auto* p=sectionParameters[i];float value=p->getValue();if(!juce::approximatelyEqual(value,reportedSections[i])){reportedSections[i]=value;p->sendValueChangedMessageToListeners(value);}}
}
ArrangerProcessor::~ArrangerProcessor() {
    stopTimer();for(auto* id:controlIds)parameters.removeParameterListener(id,this);
}
ArrangerProcessor::ArrangerProcessor():AudioProcessor(BusesProperties()),parameters(*this,nullptr,"Parameters",createParameters()) {
    arranger::Song initial;
    std::snprintf(initial.name.data(),64,"Untitled song");
    initial.count=3;
    for(int i=0;i<initial.count;++i)arranger::nameVerse(initial.sections[(size_t)i],i+1);
    enabledSections.store((1u<<initial.count)-1u);
    snapshots->fill(initial);
    for(size_t i=0;i<std::size(controlIds);++i){controlValues[i]=parameters.getRawParameterValue(controlIds[i]);parameters.addParameterListener(controlIds[i],this);}
    for(int i=0;i<8;++i)for(int feedback=0;feedback<2;++feedback){auto* p=new SectionParameter(*this,i,feedback!=0);addParameter(p);sectionParameters[(size_t)(i*2+feedback)]=p;}
    reportedSections.fill(-1);
    startTimerHz(30);
}
void ArrangerProcessor::applyMidiLearn() {
    int learned=learnedTrigger.exchange(-1);
    if(learned<0)return;
    const juce::ScopedLock lock(producerLock);
    auto s=song();int section=learned/128;
    if(section>=s.count || !s.sections[(size_t)section].enabled)return;
    for(auto& item:s.sections)if(item.trigger==learned%128)item.trigger=-1;
    s.sections[(size_t)section].trigger=learned%128;update(s);
}
arranger::Song ArrangerProcessor::song() const {
    arranger::Song result;copySong(result);return result;
}
void ArrangerProcessor::copySong(arranger::Song& result,uint64_t* revisionNumber) const {
    const juce::ScopedLock lock(producerLock);
    result=(*snapshots)[(size_t)published.load()];readParameters(result);if(revisionNumber)*revisionNumber=stateRevision.load();
}
void ArrangerProcessor::update(const arranger::Song& incomingSong,bool syncControls) {
    const juce::ScopedLock lock(producerLock);
    int slot=0;while(slot==published.load() || slot==reader.load())++slot;
    // Validate in the unpublished fixed slot instead of copying entire songs on the GUI stack.
    auto& s=(*snapshots)[(size_t)slot];s=incomingSong;
    s.name.back()=0;
    std::array<bool,8> seen{};bool validOrder=true;
    for(int index:s.order) { if(index<0 || index>=8 || seen[(size_t)juce::jlimit(0,7,index)])validOrder=false;else seen[(size_t)index]=true; }
    if(!validOrder)s.order={{0,1,2,3,4,5,6,7}};
    s.count=juce::jlimit(1,8,s.count); s.numerator=4;s.denominator=4;s.transpose=juce::jlimit(-12,12,s.transpose);s.channel=juce::jlimit(1,16,s.channel);
    s.grid=juce::jlimit(40,3840,s.grid); s.transition=juce::jlimit(0,3,s.transition);
    s.offsetMs=std::isfinite(s.offsetMs) ? juce::jlimit(-300.0,300.0,s.offsetMs) : 0;
    bool any=false;for(int i=0;i<s.count;++i)any|=s.sections[(size_t)i].enabled;if(!any)s.sections[0].enabled=true;
    s.tempo=std::isfinite(s.tempo) ? juce::jlimit(20.0,300.0,s.tempo) : 120;
    for(auto& section:s.sections) {
        section.name.back()=0; section.bars=juce::jlimit(1,64,section.bars);
        section.trigger=juce::jlimit(-1,127,section.trigger); section.next=juce::jlimit(-1,s.count-1,section.next);
        section.channel=juce::jlimit(1,16,section.channel);
        section.count=juce::jlimit(0,arranger::maxNotes,section.count);
        for(int i=0;i<section.count;++i) {
            auto& n=section.notes[(size_t)i]; n.pitch=juce::jlimit(0,127,n.pitch);
            n.velocity=juce::jlimit(1,127,n.velocity); n.channel=juce::jlimit(1,16,n.channel);
            n.start=juce::jlimit<int64_t>(0,64*32*960,n.start); n.duration=juce::jlimit<int64_t>(1,64*32*960,n.duration);
        }
        section.laneCount=juce::jlimit(0,arranger::maxLanes,section.laneCount);
        std::array<bool,arranger::ccCount> used{};
        int validLanes=0;
        for(int i=0;i<section.laneCount;++i) {
            auto& lane=section.lanes[(size_t)i];
            lane.cc=juce::jlimit(0,arranger::ccCount-1,lane.cc);
            if(used[(size_t)lane.cc])continue;
            used[(size_t)lane.cc]=true;
            lane.nodeCount=juce::jlimit(0,arranger::maxNodes,lane.nodeCount);
            for(int j=0;j<lane.nodeCount;++j) {
                auto& n=lane.nodes[(size_t)j];
                n.tick=juce::jlimit<int64_t>(0,64*32*960,n.tick);
                n.value=juce::jlimit(0,127,n.value);
            }
            std::sort(lane.nodes.begin(),lane.nodes.begin()+lane.nodeCount,[](auto a,auto b){return a.tick<b.tick;});
            section.lanes[(size_t)validLanes++]=lane;
        }
        section.laneCount=validLanes;
    }
    unsigned enabled=0;for(int i=0;i<s.count;++i)if(s.sections[(size_t)i].enabled)enabled|=1u<<i;
    enabledSections.store(enabled);if(syncControls)writeParameters(s);else readParameters(s);
    published.store(slot);stateRevision.fetch_add(1);
}
void ArrangerProcessor::prepareToPlay(double sampleRate,int block) {
    stopAudition();rate=sampleRate; input.ensureSize((size_t)std::max(65536,block*32)); reset.store(true);
}
void ArrangerProcessor::processBlock(juce::AudioBuffer<float>& a,juce::MidiBuffer& m) { process(a,m,false); }
void ArrangerProcessor::processBlockBypassed(juce::AudioBuffer<float>& a,juce::MidiBuffer& m) { process(a,m,true); }
void ArrangerProcessor::process(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi,bool bypass) {
    juce::ScopedNoDenormals noDenormals; audio.clear();
    int slot; do { slot=published.load(); reader.store(slot); } while(slot!=published.load());
    renderSong=(*snapshots)[(size_t)slot];
    readParameters(renderSong);const auto& s=renderSong;
    double tempo=s.tempo,beat=manualBeat,barGridOrigin=0; int num=4,den=4;
    bool play=s.manual && s.run,available=false,meter=false;
    if(!s.manual) if(auto* head=getPlayHead()) if(auto p=head->getPosition()) {
        if(auto t=p->getBpm()) if(std::isfinite(*t) && *t>0) tempo=*t;
        if(auto ts=p->getTimeSignature()) { num=std::max(1,ts->numerator); den=std::max(1,ts->denominator); meter=true; }
        if(auto ppq=p->getPpqPosition()) if(std::isfinite(*ppq)) { beat=*ppq; available=true; }
        if(auto downbeat=p->getPpqPositionOfLastBarStart())
            if(std::isfinite(*downbeat)) barGridOrigin=*downbeat;
        play=p->getIsPlaying() && available;
    }
    if(s.manual) available=true;
    double step=tempo/(60*rate),bar=num*4.0/den;
    // Positive offset delays the generated pattern; triggers always use the unshifted host timeline.
    double shift=s.offsetMs*tempo/60000.0;
    bool discontinuity=engine.running && (std::abs(beat-expectedBeat)>std::max(.01,step*4) || std::abs(bar-engine.lastBar)>1e-9);
    auto rawEmit=[&](int at,bool on,int ch,int pitch,int velocity) {
        midi.addEvent(on ? juce::MidiMessage::noteOn(ch,pitch,(juce::uint8)velocity) : juce::MidiMessage::noteOff(ch,pitch),at);
    };
    auto emit=[&](int at,bool on,int ch,int pitch,int velocity){if(pitch!=auditionPitch || ch!=auditionChannel)rawEmit(at,on,ch,pitch,velocity);};
    input.swapWith(midi); midi.clear();
    const bool resetting=reset.exchange(false),retarget=lastTranspose!=s.transpose || lastChannel!=s.channel;
    if(resetting || discontinuity || bypass || !play) {
        engine.flush(0,emit); engine.queued=-1; engine.running=false;
    }
    if(play && !bypass && !engine.running) {
        // Hosts may start their timeline at a nonzero PPQ or just before a bar boundary.
        engine.origin=beat; engine.lastTick=-1; engine.running=true;
    }
    if(retarget)engine.flush(0,emit);
    if(resetting || retarget || bypass)releaseAudition(midi,0,beat-shift,false);
    lastTranspose=s.transpose;lastChannel=s.channel;
    renderSong.denominator=den;
    engine.lastBar=bar;
    engine.barGridOrigin=barGridOrigin;
    int request=requested.exchange(-1);
    if(request==-2) engine.queued=-1;
    else if(request>=0) engine.select(request,beat,bar,s,0,emit);
    const auto audition=auditionCommand.load();
    if(audition!=lastAuditionCommand || retarget){
        const bool released=(audition&0x8000)!=0;
        // A complete click can arrive between audio blocks: give that missed press a short audition.
        const bool quickClick=released && (audition>>16)-(lastAuditionCommand>>16)>1;
        lastAuditionCommand=audition;releaseAudition(midi,0,beat-shift,true);
        int pitch=(int)(audition&255)-1+s.transpose,velocity=(int)((audition>>8)&127);
        if(!bypass && (!released || quickClick) && velocity>0 && pitch>=0 && pitch<128 && !forwarded[(size_t)(s.channel-1)][(size_t)pitch]){
            for(const auto& voice:engine.voices)if(voice.active && voice.pitch==pitch && voice.channel==s.channel){rawEmit(0,false,s.channel,pitch,0);break;}
            auditionPitch=pitch;auditionChannel=s.channel;auditionFrames=released ? (int)(rate*.05)+1:0;rawEmit(0,true,s.channel,pitch,velocity);
        }
    }
    auto it=input.begin(); const auto end=input.end();
    const int frames=audio.getNumSamples();
    // MIDI-only host callbacks may contain no audio frames, including while stopped.
    for(int sample=0;sample<std::max(1,frames);++sample) {
        double now=beat+sample*step;
        if(frames>0 && auditionFrames>0 && --auditionFrames==0)releaseAudition(midi,sample,now-shift,true);
        while(it!=end && (frames==0 || (*it).samplePosition<=sample)) {
            auto msg=(*it).getMessage(); ++it;
            int ch=msg.getChannel()-1,pitch=msg.isNoteOnOrOff() ? msg.getNoteNumber() : 0;
            bool trigger=false;
            if(msg.isNoteOnOrOff()) {
                auto& eaten=consumed[(size_t)ch][(size_t)pitch];
                if(msg.isNoteOff() && eaten) { --eaten; trigger=true; }
                if(msg.isNoteOn() && !bypass) {
                    int learning=learnSlot.exchange(-1);
                    if(learning>=0 && learning<s.count && s.sections[(size_t)learning].enabled) {
                        learnedTrigger.store(learning*128+pitch);if(eaten<65535)++eaten;trigger=true;
                    }
                }
                if(msg.isNoteOn() && !bypass && !trigger) for(int i=0;i<s.count;++i) if(s.sections[(size_t)i].enabled && s.sections[(size_t)i].trigger==pitch) {
                    engine.select(i,now,bar,s,sample,emit); if(eaten<65535)++eaten; trigger=true; break;
                }
                auto& passed=forwarded[(size_t)ch][(size_t)pitch];
                if(!trigger && ((msg.isNoteOff() && passed) || s.passNotes || bypass)) {
                    if(pitch==auditionPitch && ch+1==auditionChannel)releaseAudition(midi,sample,now-shift,false);
                    if(msg.isNoteOn()) {
                        for(auto& v:engine.voices) if(v.active && v.channel==ch+1 && v.pitch==pitch) {
                            emit(sample,false,v.channel,v.pitch,0); v.active=false;
                        }
                    }
                    midi.addEvent(msg,sample); passed=msg.isNoteOn();
                }
            } else if(bypass || !msg.isController() || s.passCC) midi.addEvent(msg,sample);
        }
        if(frames>0 && engine.running && !bypass) {
            engine.step(now-shift,bar,s,sample,emit);
            if(now-shift>=engine.origin && --ccClock<=0) {
                ccClock=std::max(1,(int)(rate/200));
                const auto& section=s.sections[(size_t)engine.active];
                for(int i=0;i<section.laneCount;++i) {
                    const auto& lane=section.lanes[(size_t)i];
                    int value=engine.controller(now-shift,bar,section.bars,lane);
                    auto& lastNumber=engine.lastController[(size_t)i];
                    auto& lastValue=engine.lastCCValue[(size_t)i];
                    if(value>=0 && (lane.cc!=lastNumber || value!=lastValue))
                        midi.addEvent(juce::MidiMessage::controllerEvent(s.channel,lane.cc,value),sample);
                    lastNumber=lane.cc;
                    lastValue=value;
                }
                std::fill(engine.lastCCValue.begin()+section.laneCount,engine.lastCCValue.end(),-1);
            }
        }
    }
    input.clear(); expectedBeat=beat+audio.getNumSamples()*step;
    if(s.manual) manualBeat=play ? expectedBeat : 0;
    engine.running=play && !bypass;
    playing.store(engine.active); queued.store(engine.queued); running.store(engine.running);
    position.store(std::fmod(std::max(0.0,expectedBeat-shift-engine.origin),s.sections[(size_t)engine.active].bars*bar));
    bpm.store(tempo); numerator.store(num); denominator.store(den); hostMeter.store(meter);
    reader.store(-1);
}
void ArrangerProcessor::setAuditionCommand(uint16_t payload){
    auto previous=auditionCommand.load();
    while(!auditionCommand.compare_exchange_weak(previous,((previous+0x10000u)&~uint64_t{0xffff})|(payload==0x8000 ? (previous&0x7fff)|0x8000:payload))){}
}
void ArrangerProcessor::auditionNote(int pitch,int velocity){
    if(pitch<0 || pitch>127){stopAudition();return;}
    setAuditionCommand((uint16_t)((pitch+1)|(juce::jlimit(1,127,velocity)<<8)));
}
void ArrangerProcessor::releaseAudition(juce::MidiBuffer& midi,int sample,double beat,bool restorePattern){
    if(auditionPitch<0)return;
    midi.addEvent(juce::MidiMessage::noteOff(auditionChannel,auditionPitch),sample);
    if(restorePattern && engine.running)for(const auto& voice:engine.voices)
        if(voice.active && voice.pitch==auditionPitch && voice.channel==auditionChannel && voice.end>beat)
            midi.addEvent(juce::MidiMessage::noteOn(voice.channel,voice.pitch,(juce::uint8)voice.velocity),sample);
    auditionPitch=-1;auditionFrames=0;
}
void ArrangerProcessor::getStateInformation(juce::MemoryBlock& data) {
    applyMidiLearn();auto s=song(); juce::ValueTree root("Arranger"); root.setProperty("version",1,nullptr);
    root.setProperty("name",juce::String(s.name.data()),nullptr);
    root.setProperty("count",s.count,nullptr); root.setProperty("num",s.numerator,nullptr); root.setProperty("den",s.denominator,nullptr);
    root.setProperty("transpose",s.transpose,nullptr);root.setProperty("channel",s.channel,nullptr);
    root.setProperty("grid",s.grid,nullptr); root.setProperty("transition",s.transition,nullptr);
    root.setProperty("passNotes",s.passNotes,nullptr); root.setProperty("passCC",s.passCC,nullptr);
    root.setProperty("offset",s.offsetMs,nullptr); root.setProperty("manual",s.manual,nullptr); root.setProperty("tempo",s.tempo,nullptr);
    for(int i=0;i<s.count;++i) {
        const auto& section=s.sections[(size_t)i]; juce::ValueTree t("Section");
        t.setProperty("enabled",section.enabled,nullptr);t.setProperty("order",s.order[(size_t)i],nullptr);
        t.setProperty("slot",i,nullptr); t.setProperty("name",juce::String(section.name.data()),nullptr);
        t.setProperty("bars",section.bars,nullptr); t.setProperty("trigger",section.trigger,nullptr);
        t.setProperty("next",section.next,nullptr);
        for(int j=0;j<section.count;++j) { const auto& n=section.notes[(size_t)j]; juce::ValueTree v("Note");
            v.setProperty("pitch",n.pitch,nullptr); v.setProperty("velocity",n.velocity,nullptr);
            v.setProperty("start",(juce::int64)n.start,nullptr); v.setProperty("duration",(juce::int64)n.duration,nullptr); t.appendChild(v,nullptr);
        }
        juce::ValueTree automation("Automation");
        for(int laneIndex=0;laneIndex<section.laneCount;++laneIndex) {
            const auto& lane=section.lanes[(size_t)laneIndex];
            juce::ValueTree controller("Controller");
            controller.setProperty("cc",lane.cc,nullptr);
            for(int j=0;j<lane.nodeCount;++j) {
                const auto& n=lane.nodes[(size_t)j];
                juce::ValueTree v("Node");
                v.setProperty("tick",(juce::int64)n.tick,nullptr);
                v.setProperty("value",n.value,nullptr);
                controller.appendChild(v,nullptr);
            }
            automation.appendChild(controller,nullptr);
        }
        t.appendChild(automation,nullptr);
        root.appendChild(t,nullptr);
    }
    copyXmlToBinary(*root.createXml(),data);
}
void ArrangerProcessor::setStateInformation(const void* data,int size) {
    auto xml=getXmlFromBinary(data,size); if(!xml || !xml->hasTagName("Arranger")) return;
    auto root=juce::ValueTree::fromXml(*xml); if((int)root.getProperty("version")!=1) return;
    arranger::Song s; std::snprintf(s.name.data(),64,"%s",root.getProperty("name","Untitled song").toString().toRawUTF8()); s.count=(int)root.getProperty("count",1); s.numerator=(int)root.getProperty("num",4); s.denominator=(int)root.getProperty("den",4);
    s.transpose=(int)root.getProperty("transpose",0);s.channel=(int)root.getProperty("channel",1);
    s.grid=(int)root.getProperty("grid",240); s.transition=(int)root.getProperty("transition",0);
    s.passNotes=(bool)root.getProperty("passNotes",true); s.passCC=(bool)root.getProperty("passCC",true);
    s.offsetMs=(double)root.getProperty("offset",0); s.manual=(bool)root.getProperty("manual",false); s.tempo=(double)root.getProperty("tempo",120);
    for(auto t:root) {
        int slot=(int)t.getProperty("slot",-1); if(!t.hasType("Section") || slot<0 || slot>=8) continue;
        auto& section=s.sections[(size_t)slot]; section.enabled=(bool)t.getProperty("enabled",true);s.order[(size_t)slot]=(int)t.getProperty("order",slot); std::snprintf(section.name.data(),48,"%s",t.getProperty("name").toString().toRawUTF8());
        section.bars=(int)t.getProperty("bars",1); section.trigger=(int)t.getProperty("trigger",-1); section.next=(int)t.getProperty("next",-1);
        section.channel=(int)t.getProperty("channel",1);
        for(auto v:t) {
            if(v.hasType("Note") && section.count<arranger::maxNotes) section.notes[(size_t)section.count++]={
                (int)v.getProperty("pitch",60),(int)v.getProperty("velocity",100),(int)v.getProperty("channel",1),
                (juce::int64)v.getProperty("start",0),(juce::int64)v.getProperty("duration",240)};
        }
        auto readLane=[](const juce::ValueTree& tree,arranger::CCLane& lane) {
            lane.cc=(int)tree.getProperty("cc",11);
            for(auto v:tree)
                if(v.hasType("Node") && lane.nodeCount<arranger::maxNodes)
                    lane.nodes[(size_t)lane.nodeCount++]={(juce::int64)v.getProperty("tick",0),(int)v.getProperty("value",64)};
        };
        auto automation=t.getChildWithName("Automation");
        if(automation.isValid()) {
            section.laneCount=0;
            for(auto controller:automation)
                if(controller.hasType("Controller") && section.laneCount<arranger::maxLanes)
                    readLane(controller,section.lanes[(size_t)section.laneCount++]);
        } else {
            readLane(t,section.lanes[0]);
            section.laneCount=t.hasProperty("cc") || section.lanes[0].nodeCount>0 ? 1 : 0;
        }
    }
    if(!root.hasProperty("channel"))for(int i=0;i<juce::jlimit(1,8,s.count);++i)if(s.sections[(size_t)i].enabled){s.channel=s.sections[(size_t)i].channel;break;}
    cancelMidiLearn();stopAudition();
    update(s); reset.store(true);
}
juce::AudioProcessorEditor* ArrangerProcessor::createEditor() { return new ArrangerEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ArrangerProcessor(); }
