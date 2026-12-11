// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativeModulationProcessor.h"
#include "../Shared/MidiControls.h"
#include "../Shared/ModulationParameters.h"
#include <random>

GenerativeModulationProcessor::GenerativeModulationProcessor()
    : AudioProcessor(BusesProperties()), parameters(*this,nullptr,"GenerativeModulation",createParameters())
{
    random.reset((int)(std::random_device{}() & 0x7fffffffu));
    (*banks)[0][1].type=modulator::Type::random;
    for(auto& value:readouts) value.store(-1,std::memory_order_relaxed);
    for (size_t i=0;i<values.size();++i) values[i]=parameters.getRawParameterValue(ids[i]);
}

juce::AudioProcessorValueTreeState::ParameterLayout GenerativeModulationProcessor::createParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{ids[channel],1},"Output MIDI Channel",1,16,1));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{ids[mode],1},"Playback Mode",
        juce::StringArray{"Transport","Manual"},0));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ids[run],1},"Run",false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ids[sync],1},"Tempo Sync",false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ids[passCC],1},"MIDI CC Pass-through",true));
    layout.add(keys_assist::fadeInParameter(1));
    return layout;
}

void GenerativeModulationProcessor::prepareToPlay(double rate,int)
{
    incoming.ensureSize(65536);
    playback.prepare(rate);
    sampleRate=rate;
    resetRequested.store(true);
}

void GenerativeModulationProcessor::releaseResources()
{
    resetRequested.store(true);
    playback.reset();
    running.store(false);
}

void GenerativeModulationProcessor::processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi)
{
    process(audio,midi,false);
}

void GenerativeModulationProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi)
{
    process(audio,midi,true);
}

modulator::Bank GenerativeModulationProcessor::modulators() const
{
    const juce::ScopedLock lock(bankLock);
    return (*banks)[(size_t)published.load()];
}

void GenerativeModulationProcessor::publishModulators(const modulator::Bank& bank)
{
    const juce::ScopedLock lock(bankLock);
    // The third bank is available while audio reads one and the GUI publishes another.
    int next=0;
    while(next==published.load() || next==reader.load()) ++next;
    (*banks)[(size_t)next]=bank;
    published.store(next);
    revision.fetch_add(1);
}

void GenerativeModulationProcessor::setModulator(int cc,const modulator::Modulator& mod)
{
    if (!juce::isPositiveAndBelow(cc,modulator::controllerCount)) return;
    const juce::ScopedLock lock(bankLock);
    auto bank=modulators();
    bank[(size_t)cc]=mod;
    publishModulators(bank);
}

bool GenerativeModulationProcessor::moveModulator(int from,int to)
{
    if (!juce::isPositiveAndBelow(from,modulator::controllerCount) ||
        !juce::isPositiveAndBelow(to,modulator::controllerCount)) return false;
    const juce::ScopedLock lock(bankLock);
    auto bank=modulators();
    if (bank[(size_t)from].type==modulator::Type::absent || bank[(size_t)to].type!=modulator::Type::absent) return false;
    std::swap(bank[(size_t)from],bank[(size_t)to]);
    publishModulators(bank);
    return true;
}

void GenerativeModulationProcessor::process(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi,bool bypassed)
{
    using namespace modulator;
    constexpr int expression=keys_assist::expressionCC;
    audio.clear();
    const int frames=audio.getNumSamples();
    auto read=[&](Parameter id) { return values[id]->load(std::memory_order_relaxed); };
    const bool transport=read(mode)<.5f;
    const auto host=playback.read(*this,transport,frames);
    beatsPerBar.store(host.beatsPerBar,std::memory_order_relaxed);
    const bool synced=read(sync)>.5f;
    const double bpm=juce::jlimit(1.,1000.,host.bpm), beatsPerSecond=bpm/60;
    const int outputChannel=(int)read(channel);
    const float fadeSeconds=read(fadeIn);
    const bool enabled=!bypassed && playback.canRender(frames) && (transport ? host.playing : read(run)>.5f);
    const bool holdFade=transport && !host.playing && !bypassed;
    const bool passCCs=bypassed || read(passCC)>.5f;
    const bool restart=resetRequested.exchange(false) || host.discontinuity || activeChannel!=outputChannel;
    auto samples=[&](double seconds) { return std::max<int64_t>(1,std::llround(seconds*sampleRate)); };

    incoming.clear();
    incoming.addEvents(midi,0,-1,0);
    midi.clear();
    auto send=[&](int channelNumber,int cc,int value,int sample) {
        midi.addEvent(juce::MidiMessage::controllerEvent(channelNumber,cc,value),sample);
    };
    auto publishValue=[&](int cc,int value) { readouts[(size_t)cc].store(value,std::memory_order_relaxed); };
    auto output=[&](int cc,int raw,int64_t at) {
        auto& voice=voices[(size_t)cc];
        const int value=cc==expression ? keys_assist::fadedExpression(raw,at,fadeEnd) : raw;
        int& last=cc==expression ? expressionValue : voice.last;
        if (value!=last) {
            send(activeChannel,cc,value,(int)(at-clock));
            last=value;
            publishValue(cc,value);
        }
        voice.last=value;
    };

    if (playing && (!enabled || restart)) {
        const bool interrupted=fadeEnd>=clock;
        const bool keepExpression=(holdFade && interrupted) ||
            (enabled && activeChannel==outputChannel && fadeSeconds>0);
        const auto& expressionVoice=voices[(size_t)expression];
        const int resting=expressionVoice.triggered ? expressionVoice.rest : 127;
        if (holdFade && interrupted) heldExpression.hold(activeChannel,resting);
        for (int cc=0;cc<controllerCount;++cc) {
            const auto& voice=voices[(size_t)cc];
            if (voice.triggered && (voice.type==Type::random || voice.type==Type::lfo)) {
                if (cc!=expression || !keepExpression) send(activeChannel,cc,voice.rest,0);
            } else if (cc==expression && interrupted && !keepExpression && expressionValue!=resting) {
                send(activeChannel,cc,resting,0);
            }
            publishValue(cc,-1);
            positions[(size_t)cc].store(-1,std::memory_order_relaxed);
        }
        playing=false;
    }
    if (enabled && !playing) {
        clock=0;
        voices={};
        activeChannel=outputChannel;
        const auto duration=keys_assist::fadeSamples(fadeSeconds,sampleRate);
        fadeEnd=duration>0 ? duration : -1;
        nextFadeUpdate=0;
        expressionValue=-1;
        heldExpression.resume(activeChannel,duration>0,[&](int oldChannel,int value) {
            send(oldChannel,expression,value,0);
        });
        if (duration>0) output(expression,127,0);
        playing=true;
    }

    int bankSlot;
    do { bankSlot=published.load(); reader.store(bankSlot); } while(bankSlot!=published.load());
    const auto& bank=(*banks)[(size_t)bankSlot];
    std::array<int,controllerCount> active{};
    int count=0;
    if (playing) for (int cc=0;cc<controllerCount;++cc) {
        const auto& mod=bank[(size_t)cc];
        auto& voice=voices[(size_t)cc];
        if (voice.type!=mod.type || (mod.type!=Type::random && voice.trigger!=mod.trigger)) {
            if (voice.triggered && (voice.type==Type::random || voice.type==Type::lfo)) {
                if (cc!=expression || clock>fadeEnd) send(activeChannel,cc,voice.rest,0);
            }
            if (cc==expression) expressionValue=-1;
            publishValue(cc,-1);
            positions[(size_t)cc].store(-1,std::memory_order_relaxed);
            voice={};
            voice.type=mod.type;
            voice.trigger=mod.trigger;
            voice.triggered=mod.type==Type::random || (mod.type!=Type::absent && mod.trigger==Trigger::start);
            voice.next=voice.phaseTime=clock;
            if (cc==expression && clock<=fadeEnd) nextFadeUpdate=clock;
        }
        if (mod.type==Type::absent) continue;
        if (voice.type==Type::random && synced && wasSynced && std::abs(lastBpm-bpm)>.001) {
            voice.random.rescale(clock,lastBpm/bpm);
            voice.next=clock;
        }
        active[(size_t)count++]=cc;
    }
    wasSynced=synced;
    lastBpm=bpm;

    auto render=[&](int begin,int end) {
        if (!playing || begin>=end) return;
        const auto first=clock+begin, limit=clock+end;
        for (int index=0;index<count;++index) {
            const int cc=active[(size_t)index];
            auto& voice=voices[(size_t)cc];
            if (!voice.triggered) continue;
            const auto& mod=bank[(size_t)cc];
            if (mod.type==Type::random) {
                const auto settings=mod.randomSettings(cc);
                voice.rest=settings.restingValue();
                for (auto at=std::max(first,voice.next);at<limit;at=voice.next) {
                    const int raw=voice.random.valueAt(at,settings,synced,bpm,random,samples);
                    output(cc,raw,at);
                    voice.random.last=raw;
                    voice.next=at+samples(keys_assist::fadeUpdateSeconds);
                    if (synced) voice.next=std::min(voice.next,voice.random.retarget);
                    if (cc==expression && at<fadeEnd) voice.next=std::min(voice.next,fadeEnd);
                }
            } else {
                const bool envelope=mod.type==Type::envelope;
                const auto [low,high]=mod.valueBounds();
                const auto period=envelope ? host.barBeats*barLengths[mod.envelopeLength]/beatsPerSecond
                    : mod.lfoSync ? lfoBeats(mod.period)/beatsPerSecond : lfoSeconds(mod.period);
                const double speed=1/(period*sampleRate);
                const bool repeat=!envelope || mod.loop;
                auto advance=[&](int64_t at) {
                    voice.phase+=(at-voice.phaseTime)*speed;
                    voice.phase=repeat ? std::max(0.,voice.phase-std::floor(voice.phase+1e-10))
                                       : std::min(1.,voice.phase);
                    voice.phaseTime=at;
                };
                for (auto at=std::max(first,voice.next);at<limit;at=voice.next) {
                    advance(at);
                    const int raw=envelope ? envelopeValue(mod,voice.phase)
                        : mod.waveformAt(voice.phase);
                    voice.rest=envelope ? raw : (low+high+1)/2;
                    output(cc,raw,at);
                    voice.next=at+samples(.005);
                    if (envelope && voice.phase<1) {
                        const double untilEnd=std::ceil((1-voice.phase)/speed-1e-10);
                        if (untilEnd<voice.next-at) voice.next=at+std::max<int64_t>(1,(int64_t)untilEnd);
                    }
                    if (cc==expression && at<fadeEnd) voice.next=std::min(voice.next,fadeEnd);
                }
                advance(limit);
            }
        }
        const auto& voice=voices[(size_t)expression];
        if (voice.type==Type::absent || !voice.triggered)
            for (auto at=std::max(nextFadeUpdate,first);at<limit && at<=fadeEnd;at=nextFadeUpdate) {
                output(expression,127,at);
                nextFadeUpdate=at==fadeEnd ? at+1 : std::min(fadeEnd,at+samples(keys_assist::fadeUpdateSeconds));
            }
    };

    int cursor=0;
    for (const auto message:incoming) {
        const int status=message.data[0], kind=status&0xf0;
        const int at=juce::jlimit(0,std::max(0,frames-1),message.samplePosition);
        if (message.numBytes==3 && message.data[1]<128) {
            auto& pitches=heldNotes[(size_t)(status&15)];
            auto& held=pitches[message.data[1]];
            const bool noteOn=kind==0x90 && message.data[2]>0;
            if (noteOn) {
                const bool firstNote=notesHeld==0;
                if (held<65535) { ++held; ++notesHeld; }
                if (playing) {
                    render(cursor,at);
                    cursor=at;
                    for (int i=0;i<count;++i) {
                        const int cc=active[(size_t)i];
                        auto& voice=voices[(size_t)cc];
                        if (voice.type==Type::random || voice.trigger==Trigger::start ||
                            (voice.trigger==Trigger::firstNote && !firstNote)) continue;
                        voice.triggered=true;
                        voice.phase=0;
                        voice.next=clock+at+samples(.005);
                        voice.phaseTime=clock+at;
                        const auto& mod=bank[(size_t)cc];
                        const bool envelope=mod.type==Type::envelope;
                        const int raw=envelope ? envelopeValue(mod,0) : mod.waveformAt(0);
                        const auto [low,high]=mod.valueBounds();
                        voice.rest=envelope ? raw : (low+high+1)/2;
                        output(cc,raw,clock+at);
                    }
                }
            } else if (kind==0x80 || kind==0x90) {
                if (held>0) { --held; --notesHeld; }
            } else if (kind==0xb0 && (message.data[1]==120 || message.data[1]==123)) {
                for (auto& pitch:pitches) { notesHeld-=pitch; pitch=0; }
            }
        }
        if (passCCs || kind!=0xb0) midi.addEvent(message.data,message.numBytes,at);
    }
    render(cursor,frames);
    if (playing) clock+=frames;
    for (int i=0;i<count;++i) {
        const auto cc=(size_t)active[(size_t)i];
        const auto& voice=voices[cc];
        if (voice.type!=Type::random && voice.triggered)
            positions[cc].store((float)voice.phase,std::memory_order_relaxed);
    }
    reader.store(-1);
    running.store(playing,std::memory_order_relaxed);
}

void GenerativeModulationProcessor::getStateInformation(juce::MemoryBlock& data)
{
    auto state=parameters.copyState();
    juce::ValueTree list("Modulators");
    const auto bank=modulators();
    for(int cc=0;cc<modulator::controllerCount;++cc) {
        const auto& mod=bank[(size_t)cc];
        if (mod.type==modulator::Type::absent) continue;
        juce::ValueTree entry("Modulator");
        auto write=[&](const char* key,int value) { entry.setProperty(key,value,nullptr); };
        write("cc",cc);
        write("type",(int)mod.type);
        auto writeVariation=[&](const char* base,const char* amount,keys_assist::Variation setting) {
            entry.setProperty(base,setting.base,nullptr);
            entry.setProperty(amount,setting.amount,nullptr);
        };
        writeVariation("valueBase","valueVariation",mod.value);
        writeVariation("waitBase","waitVariation",mod.wait);
        writeVariation("glideBase","glideVariation",mod.glide);
        write("wave",(int)mod.waveform);
        write("period",mod.period);
        write("lfoSync",mod.lfoSync);
        write("phase",mod.phaseDegrees);
        write("invert",mod.invert);
        write("length",mod.envelopeLength);
        write("loop",mod.loop);
        write("trigger",(int)mod.trigger);
        for (int i=0;i<mod.nodeCount;++i) {
            const auto& node=mod.nodes[(size_t)i];
            juce::ValueTree point("Node");
            point.setProperty("tick",node.tick,nullptr);
            point.setProperty("value",node.value,nullptr);
            entry.appendChild(point,nullptr);
        }
        list.appendChild(entry,nullptr);
    }
    state.appendChild(list,nullptr);
    copyXmlToBinary(*state.createXml(),data);
}

void GenerativeModulationProcessor::setStateInformation(const void* data,int size)
{
    using namespace modulator;
    const auto xml=getXmlFromBinary(data,size);
    if (!xml || !xml->hasTagName(parameters.state.getType().toString())) return;
    auto state=juce::ValueTree::fromXml(*xml);
    auto manualRun=state.getChildWithProperty("id",ids[run]);
    if (!manualRun.isValid()) return;
    manualRun.setProperty("value",0,nullptr);

    Bank bank;
    const auto syncParameter=state.getChildWithProperty("id",ids[sync]);
    const bool legacySync=(double)syncParameter.getProperty("value",0.)>.5;
    if (const auto list=state.getChildWithName("Modulators");list.isValid()) {
        for (auto entry:list) {
            auto read=[&](const char* key,int fallback,int maximum) {
                return juce::jlimit(0,maximum,(int)entry.getProperty(key,fallback));
            };
            const int cc=(int)entry.getProperty("cc",-1);
            const int type=(int)entry.getProperty("type",0);
            if (!entry.hasType("Modulator") || cc<0 || cc>=controllerCount || type<1 || type>3) continue;
            auto& mod=bank[(size_t)cc];
            mod.type=(Type)type;
            auto readVariation=[&](const char* base,const char* amount,const char* low,const char* high,
                                   int initialLow,int initialHigh,int maximum) {
                if (!entry.hasProperty(base))
                    return keys_assist::Variation::fromEndpoints(read(low,initialLow,maximum),
                                                                 read(high,initialHigh,maximum));
                auto readHalfStep=[&](const char* property) {
                    return std::round(2*juce::jlimit(0.,(double)maximum,(double)entry.getProperty(property,0.)))*.5;
                };
                return keys_assist::Variation{readHalfStep(base),readHalfStep(amount)};
            };
            mod.value=readVariation("valueBase","valueVariation","min","max",0,127,127);
            mod.wait=readVariation("waitBase","waitVariation","waitMin","waitMax",25,45,100);
            mod.glide=readVariation("glideBase","glideVariation","glideMin","glideMax",15,35,100);
            mod.waveform=(Wave)read("wave",0,3);
            mod.period=read("period",25,100);
            mod.lfoSync=read("lfoSync",legacySync,1)!=0;
            mod.phaseDegrees=read("phase",0,360);
            mod.invert=read("invert",0,1)!=0;
            mod.envelopeLength=read("length",2,5);
            mod.loop=read("loop",1,1)!=0;
            mod.trigger=(Trigger)read("trigger",0,2);
            mod.nodeCount=0;
            for (auto point:entry) {
                if (!point.hasType("Node") || mod.nodeCount==maxNodes) continue;
                mod.nodes[(size_t)mod.nodeCount++]={juce::jlimit(0,envelopeTicks,(int)point["tick"]),
                                                   juce::jlimit(0,127,(int)point["value"])};
            }
            std::stable_sort(mod.nodes.begin(),mod.nodes.begin()+mod.nodeCount,
                             [](Node a,Node b) { return a.tick<b.tick; });
            mod.nodeCount=(int)(std::unique(mod.nodes.begin(),mod.nodes.begin()+mod.nodeCount,
                                           [](Node a,Node b) { return a.tick==b.tick; })-mod.nodes.begin());
        }
        state.removeChild(list,nullptr);
    } else {
        for (int slot=0;slot<4;++slot) {
            auto legacy=[&](int control,int fallback) {
                auto child=state.getChildWithProperty("id",keys_assist::ModulationParameters::legacyID(slot,control));
                return (int)child.getProperty("value",fallback);
            };
            if (legacy(0,0)==0) continue;
            const int cc=juce::jlimit(0,controllerCount-1,legacy(1,1));
            auto& mod=bank[(size_t)cc];
            if (mod.type!=Type::absent) continue;
            mod.type=Type::random;
            auto range=[&](int control,int low,int high,int maximum) {
                return keys_assist::Variation::fromEndpoints(juce::jlimit(0,maximum,legacy(control,low)),
                                                             juce::jlimit(0,maximum,legacy(control+1,high)));
            };
            mod.value=range(2,23,127,127);
            mod.wait=range(4,25,45,100);
            mod.glide=range(6,15,35,100);
        }
        for (int index=state.getNumChildren()-1;index>=0;--index)
            if (state.getChild(index)["id"].toString().startsWith("lfo")) state.removeChild(index,nullptr);
    }
    parameters.replaceState(state);
    publishModulators(bank);
    resetRequested.store(true);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GenerativeModulationProcessor(); }
