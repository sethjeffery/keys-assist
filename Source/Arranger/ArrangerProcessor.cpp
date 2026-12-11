// SPDX-License-Identifier: AGPL-3.0-only
#include "ArrangerProcessor.h"
#include "ArrangerEditor.h"
#include "SongState.h"
#include "../Shared/HostControls.h"
#include "../Shared/MidiControls.h"
namespace {
const char* controlIds[]={"channel","transpose","offset","transition","clock","tempo","run","passNotes","passCC","fadeIn"};
int firstEnabledSection(unsigned enabled) {
    // Song validation always leaves at least one enabled section.
    int first=0;
    while(!(enabled & (1u<<first)))++first;
    return first;
}
class CurrentSectionParameter final : public juce::AudioProcessorParameterWithID {
public:
    explicit CurrentSectionParameter(ArrangerProcessor& p)
        : AudioProcessorParameterWithID({"currentSection",2},"Current Section",
              juce::AudioProcessorParameterWithIDAttributes{}.withMeta(true)), processor(p) {}

    float getValue() const override { return normalize(firstSectionIndex+processor.currentSectionIndex()); }
    void setValue(float value) override {
        if(!std::isfinite(value) || value<0 || value>1)return;
        const int index=juce::roundToInt(value*maxIndex);
        if(index<legacyIndex)return;
        const auto enabled=processor.enabledSections.load();
        const int slot=index==legacyIndex ? firstEnabledSection(enabled) : index-firstSectionIndex;
        if(enabled & (1u<<slot))processor.request(slot);
    }
    float getDefaultValue() const override { return normalize(firstSectionIndex); }
    bool isDiscrete() const override { return true; }
    int getNumSteps() const override { return maxIndex+1; }
    juce::StringArray getAllValueStrings() const override {
        juce::StringArray values{"Reserved","Reserved","Reserved"};
        values.addArray(processor.sectionNames());
        return values;
    }
    juce::String getText(float value,int maxLength) const override {
        const int index=juce::roundToInt(value*maxIndex);
        const auto name=index<legacyIndex ? juce::String("Reserved") : processor.sectionName(index-firstSectionIndex);
        return maxLength>0 ? name.substring(0,maxLength) : name;
    }
    float getValueForText(const juce::String& text) const override {
        const int index=getAllValueStrings().indexOf(text,false,firstSectionIndex);
        return index>=firstSectionIndex ? normalize(index) : getValue();
    }

private:
    // MainStage gives MIDI FX values 0–2 its own bypass and channel labels.
    // Saved MainStage controls can retain the former Stopped index until the first change.
    static constexpr int legacyIndex=3, firstSectionIndex=legacyIndex+1, maxIndex=firstSectionIndex+7;
    static float normalize(int index) { return (float)index/maxIndex; }
    ArrangerProcessor& processor;
};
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
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"clock",1},"Clock",juce::StringArray{"Host Transport","Manual"},0));
    integer("tempo","Manual BPM",20,300,120);
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"run",1},"Manual Run",false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"passNotes",1},"Pass MIDI Notes",false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"passCC",1},"Pass CC",true));
    layout.add(keys_assist::fadeInParameter(2));
    return layout;
}
void ArrangerProcessor::readParameters(arranger::Song& s) const {
    s.channel=(int)controlValues[0]->load();s.transpose=(int)controlValues[1]->load();
    s.offsetMs=controlValues[2]->load();s.transition=(int)controlValues[3]->load();
    s.manual=controlValues[4]->load()>=.5f;s.tempo=controlValues[5]->load();
    s.run=controlValues[6]->load()>=.5f;s.passNotes=controlValues[7]->load()>=.5f;s.passCC=controlValues[8]->load()>=.5f;
    s.fadeIn=controlValues[9]->load();
}
void ArrangerProcessor::writeParameters(const arranger::Song& s) {
    const float values[]={(float)s.channel,(float)s.transpose,(float)s.offsetMs,(float)s.transition,s.manual?1.f:0.f,(float)s.tempo,s.run?1.f:0.f,s.passNotes?1.f:0.f,s.passCC?1.f:0.f,(float)s.fadeIn};
    for(size_t i=0;i<std::size(controlIds);++i){auto* p=parameters.getParameter(controlIds[i]);float value=p->convertTo0to1(values[i]);if(!juce::approximatelyEqual(p->getValue(),value))p->setValueNotifyingHost(value);}
}
void ArrangerProcessor::timerCallback() {
    applyMidiLearn();
    const float current=currentSection->getValue();
    const auto name=currentSection->getText(current,0);
    if(!juce::approximatelyEqual(current,reportedCurrentSection) || name!=reportedSectionName) {
        reportedCurrentSection=current;
        reportedSectionName=name;
        currentSection->sendValueChangedMessageToListeners(current);
    }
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
    addParameter(currentSection=new CurrentSectionParameter(*this));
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
int ArrangerProcessor::currentSectionIndex() const {
    const int slot=playing.load();
    const auto enabled=enabledSections.load();
    return (enabled & (1u<<slot)) ? slot : firstEnabledSection(enabled);
}
namespace {
juce::String sectionDisplayName(const arranger::Song& song,int slot) {
    if (slot==-1)
        slot=(int)std::distance(song.sections.begin(),std::find_if(song.sections.begin(),song.sections.begin()+song.count,
            [](const auto& section) { return section.enabled; }));
    if (slot<0 || slot>=8) return {};
    if (slot>=song.count || !song.sections[(size_t)slot].enabled)
        return "Section "+juce::String(slot+1)+" (unavailable)";
    return juce::String::fromUTF8(song.sections[(size_t)slot].name.data());
}
}
juce::String ArrangerProcessor::sectionName(int slot) const {
    const juce::ScopedLock lock(producerLock);
    return sectionDisplayName((*snapshots)[(size_t)published.load()],slot);
}
juce::StringArray ArrangerProcessor::sectionNames() const {
    const juce::ScopedLock lock(producerLock);
    const auto& current=(*snapshots)[(size_t)published.load()];
    juce::StringArray names;
    for (int i=-1;i<(int)current.sections.size();++i) names.add(sectionDisplayName(current,i));
    return names;
}
arranger::Song ArrangerProcessor::song() const {
    arranger::Song result;copySong(result);return result;
}
void ArrangerProcessor::copySong(arranger::Song& result,uint64_t* revisionNumber) const {
    const juce::ScopedLock lock(producerLock);
    result=(*snapshots)[(size_t)published.load()];readParameters(result);if(revisionNumber)*revisionNumber=stateRevision.load();
}
void ArrangerProcessor::update(const arranger::Song& incomingSong,bool syncControls) {
    bool namesChanged=false;
    {
        const juce::ScopedLock lock(producerLock);
        const auto& previous=(*snapshots)[(size_t)published.load()];
        int slot=0;while(slot==published.load() || slot==reader.load())++slot;
        // Validate in the unpublished fixed slot instead of copying entire songs on the GUI stack.
        auto& s=(*snapshots)[(size_t)slot];s=incomingSong;
        arranger::validateSong(s);
        namesChanged=s.count!=previous.count || !std::equal(s.sections.begin(),s.sections.begin()+s.count,
            previous.sections.begin(),[](const auto& next,const auto& old) {
                return next.enabled==old.enabled && (!next.enabled || next.name==old.name);
            });
        unsigned enabled=0;for(int i=0;i<s.count;++i)if(s.sections[(size_t)i].enabled)enabled|=1u<<i;
        enabledSections.store(enabled);if(syncControls)writeParameters(s);else readParameters(s);
        published.store(slot);stateRevision.fetch_add(1);
    }
    if (namesChanged) updateHostDisplay(ChangeDetails{}.withParameterInfoChanged(true));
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
    if(!s.manual) if(const auto p = keys_assist::hostPosition(*this)) {
        if(auto t=p->getBpm()) if(std::isfinite(*t) && *t>0) tempo=*t;
        if(auto ts=p->getTimeSignature()) { num=std::max(1,ts->numerator); den=std::max(1,ts->denominator); meter=true; }
        if(auto ppq=p->getPpqPosition()) if(std::isfinite(*ppq)) { beat=*ppq; available=true; }
        if(auto downbeat=p->getPpqPositionOfLastBarStart())
            if(std::isfinite(*downbeat)) barGridOrigin=*downbeat;
        play=p->getIsPlaying() && available;
    }
    const double meterBeat = 4.0 / den;
    const double bar = num * meterBeat;
    const double step = tempo / (60 * rate);
    // Positive offset delays the generated pattern; triggers always use the unshifted host timeline.
    double shift=s.offsetMs*tempo/60000.0;
    bool discontinuity=engine.running && (std::abs(beat-expectedBeat)>std::max(.01,step*4) || std::abs(bar-engine.lastBar)>1e-9);
    auto rawEmit=[&](int at,bool on,int ch,int pitch,int velocity) {
        midi.addEvent(on ? juce::MidiMessage::noteOn(ch,pitch,(juce::uint8)velocity) : juce::MidiMessage::noteOff(ch,pitch),at);
    };
    auto emit=[&](int at,bool on,int ch,int pitch,int velocity){if(pitch!=auditionPitch || ch!=auditionChannel)rawEmit(at,on,ch,pitch,velocity);};
    input.swapWith(midi); midi.clear();
    const bool resetting=reset.exchange(false),retarget=lastTranspose!=s.transpose || lastChannel!=s.channel;
    const bool channelChanged=lastChannel!=s.channel;
    auto expression=[&](int channel,int value,int sample) {
        midi.addEvent(juce::MidiMessage::controllerEvent(channel,keys_assist::expressionCC,value),sample);
    };
    if(resetting || discontinuity || bypass || !play) {
        engine.flush(0,emit); engine.queued=-1; engine.running=false;
    }
    const bool starting=play && !bypass && !engine.running;
    if(!engine.running || starting || channelChanged) {
        const bool replace=play && !bypass && s.fadeIn>0 && !channelChanged;
        if(fadeDuration>0 && lastExpression>=0 && lastExpression!=fadeLevel) {
            if(!s.manual && !play && !bypass) heldExpression.hold(lastChannel,fadeLevel);
            else if(!replace) expression(lastChannel,fadeLevel,0);
        }
        fadeDuration=0;
    }
    if(starting) {
        // Hosts may start their timeline at a nonzero PPQ or just before a bar boundary.
        engine.origin=beat; engine.lastTick=-1; engine.running=true;
    }
    if(engine.running && (starting || channelChanged)) {
        fadeElapsed=fadeNextUpdate=0;
        fadeDuration=keys_assist::fadeSamples(s.fadeIn,rate);
        heldExpression.resume(s.channel,fadeDuration>0,[&](int channel,int level) {
            expression(channel,level,0);
        });
        fadeLevel=127;lastExpression=-1;
        if(fadeDuration>0) {
            expression(s.channel,0,0);
            lastExpression=0;
        }
    }
    if(retarget)engine.flush(0,emit);
    if(resetting || retarget || bypass)releaseAudition(midi,0,beat-shift,false);
    lastTranspose=s.transpose;lastChannel=s.channel;
    engine.lastBar=bar;
    engine.barGridOrigin=barGridOrigin;
    int request=requested.exchange(-1);
    if(request==-2) engine.queued=-1;
    else if(request>=0) engine.select(request,beat,bar,meterBeat,s,0,emit);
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
                    engine.select(i,now,bar,meterBeat,s,sample,emit); if(eaten<65535)++eaten; trigger=true; break;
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
                    if(lane.cc==keys_assist::expressionCC && fadeDuration>0) continue;
                    const int value=engine.controller(now-shift,bar,section.bars,lane);
                    auto& lastNumber=engine.lastController[(size_t)i];
                    auto& lastValue=engine.lastCCValue[(size_t)i];
                    if(value>=0 && (lane.cc!=lastNumber || value!=lastValue))
                        midi.addEvent(juce::MidiMessage::controllerEvent(s.channel,lane.cc,value),sample);
                    lastNumber=lane.cc;
                    lastValue=value;
                }
                std::fill(engine.lastCCValue.begin()+section.laneCount,engine.lastCCValue.end(),-1);
            }
            if(fadeDuration>0) {
                if(fadeElapsed==fadeNextUpdate) {
                    const auto& section=s.sections[(size_t)engine.active];
                    fadeLevel=127;
                    for(int i=0;i<section.laneCount;++i) {
                        const auto& lane=section.lanes[(size_t)i];
                        if(lane.cc==keys_assist::expressionCC) {
                            const int value=engine.controller(std::max(now-shift,engine.origin),bar,section.bars,lane);
                            if(value>=0) fadeLevel=value;
                            break;
                        }
                    }
                    const int value=keys_assist::fadedExpression(fadeLevel,fadeElapsed,fadeDuration);
                    if(value!=lastExpression) expression(s.channel,value,sample);
                    lastExpression=value;
                    const auto interval=keys_assist::fadeSamples(keys_assist::fadeUpdateSeconds,rate);
                    fadeNextUpdate=std::min(fadeDuration,fadeElapsed+interval);
                    if(fadeElapsed==fadeDuration) fadeDuration=0;
                }
                ++fadeElapsed;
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
    applyMidiLearn();
    copyXmlToBinary(*arranger::encodeSong(song()).createXml(), data);
}
void ArrangerProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    arranger::Song restored;
    if (!xml || !arranger::decodeSong(juce::ValueTree::fromXml(*xml), restored))
        return;
    cancelMidiLearn();
    stopAudition();
    update(restored);
    reset.store(true);
}
juce::AudioProcessorEditor* ArrangerProcessor::createEditor() { return new ArrangerEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ArrangerProcessor(); }
