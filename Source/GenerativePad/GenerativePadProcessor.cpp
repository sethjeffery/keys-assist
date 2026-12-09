// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativePadProcessor.h"
#include "GenerativePadEditor.h"
#include "../Shared/MidiControls.h"
#include "../Shared/PitchClasses.h"
#include <random>
namespace {
// Ignore synchronous parameter callbacks caused by feedback or state restoration.
thread_local const GenerativePadProcessor* rootFeedback=nullptr;
uint64_t pentatonicPitches(int root,int low,int high,int scale=0);
}
GenerativePadProcessor::GenerativePadProcessor()
    : AudioProcessor(BusesProperties()),parameters(*this,nullptr,"PadPlayerV2",createParameters()) {
    engine.seedStarts((int)(std::random_device{}() & 0x7fffffffu));
    for (int i=0;i<parameterCount;++i) values[(size_t)i]=parameters.getRawParameterValue(ids[i]);
    rootParameter=parameters.getParameter(ids[root]);
    parameters.addParameterListener(ids[root],this);
    for (size_t i=0;i<keyParameters.size();++i) {
        keyParameters[i]=parameters.getParameter(keyIds[i]);
        parameters.addParameterListener(keyIds[i],this);
    }
    for (size_t key=0;key<keyboards.size();++key)
        keyboards[key].selected.store(pentatonicPitches((int)key,48,83));
    startTimerHz(30);
}
GenerativePadProcessor::~GenerativePadProcessor() {
    stopTimer();
    parameters.removeParameterListener(ids[root],this);
    for (const auto* id:keyIds) parameters.removeParameterListener(id,this);
}
void GenerativePadProcessor::parameterChanged(const juce::String& id,float value) {
    if (rootFeedback==this) return;
    if (id==ids[root]) {
        activeRoot.store(juce::roundToInt(value));
        return;
    }
    if (value<.5f) return;
    for (size_t i=0;i<keyParameters.size();++i)
        if (id==keyIds[i]) {
            activeRoot.store((int)i);
            return;
        }
}
void GenerativePadProcessor::requestRoot(int key) {
    if (key<0 || key>=(int)keyParameters.size()) return;
    activeRoot.store(key);
    auto* parameter=keyParameters[(size_t)key];
    keys_assist::sendParameterGesture(*parameter, 1.f);
    syncRootButtons();
}
void GenerativePadProcessor::syncRootButtons() {
    const juce::ScopedValueSetter<const GenerativePadProcessor*> feedback(rootFeedback,this);
    const int selected=selectedRoot();
    const float rootValue=rootParameter->convertTo0to1((float)selected);
    if (std::abs(rootParameter->getValue()-rootValue)>.001f) {
        // MainStage mapped feedback needs a complete edit gesture.
        keys_assist::sendParameterGesture(*rootParameter, rootValue);
    }
    for (size_t i=0;i<keyParameters.size();++i) {
        const float value=(int)i==selected ? 1.f : 0.f;
        if (std::abs(keyParameters[i]->getValue()-value)>.5f) keyParameters[i]->setValueNotifyingHost(value);
    }
}
juce::AudioProcessorValueTreeState::ParameterLayout GenerativePadProcessor::createParameters() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto choice=[&](int id,const char* name,juce::StringArray options,int initial) {
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{ids[id],1},name,options,initial));
    };
    auto integer=[&](int id,const char* name,int lo,int hi,int initial) {
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{ids[id],1},name,lo,hi,initial));
    };
    auto boolean=[&](int id,const char* name,bool initial) {
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ids[id],1},name,initial));
    };
    juce::StringArray roots;
    for (const auto* name:keys_assist::pitchClassNames) roots.add(name);
    choice(root,"Root Key",roots,2);
    for (int i=0;i<roots.size();++i)
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{keyIds[i],2},
            "Root "+roots[i],i==2,juce::AudioParameterBoolAttributes{}.withMeta(true)));
    auto time=[&](int id,const char* name,float minimum,float initial) {
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{ids[id],1},name,
            juce::NormalisableRange<float>{minimum,60.f,.1f},initial));
    };
    time(movementMin,"Movement Min",.1f,5);
    time(movementMax,"Movement Max",.1f,15);
    time(spaceMin,"Space Min",0,0);
    time(spaceMax,"Space Max",0,0);
    boolean(sync,"Tempo Sync",false);
    boolean(chordMovement,"Chord Movement",true);
    integer(densityMin,"Density Min (notes)",0,8,1);
    integer(densityMax,"Density Max (notes)",0,8,3);
    integer(jumpBias,"Jump Bias",0,100,50);
    integer(channel,"MIDI Channel",1,16,1);
    choice(mode,"Playback Mode",{"Transport","Manual"},0);
    boolean(run,"Run",false);
    keys_assist::ModulationParameters::addTo(layout);
    boolean(passThrough,"MIDI Note Pass-through",true);
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ids[ccPassThrough],2},
        "MIDI CC Pass-through",true));
    juce::StringArray tonicChannels{"Any channel"};
    for (int midiChannel=1;midiChannel<=16;++midiChannel)
        tonicChannels.add(juce::String(midiChannel));
    juce::StringArray tonicOctaves{"Any octave"};
    for (int octave=-1;octave<=9;++octave)
        tonicOctaves.add("C"+juce::String(octave));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{ids[tonicChannel],3},
        "Tonic MIDI Channel",tonicChannels,0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{ids[tonicOctave],3},
        "Tonic MIDI Octave",tonicOctaves,0));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ids[tonicFromMidi],3},
        "Tonic from MIDI",false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ids[consumeTonic],3},
        "Consume Tonic Notes",true));
    integer(velocityMin,"Velocity Min",1,127,90);
    integer(velocityMax,"Velocity Max",1,127,110);
    layout.add(keys_assist::fadeInParameter(4));
    return layout;
}
namespace {
constexpr int textureLow=60, textureHigh=71, thickLow=54, thickHigh=77, melodicLow=67, melodicHigh=83;
uint64_t pentatonicPitches(int root,int low,int high,int scale) {
    uint64_t result=0;
    for (int note=low;note<=high;++note)
        if (generative::ScaleEngine::contains(note,root,scale))
            result|=uint64_t{1}<<(note-generative::firstPitch);
    return result;
}
struct Preset { int low,high,densityMin,densityMax; float durationMin,durationMax,restMin,restMax; };
constexpr Preset presets[]={
    {0,0,0,0,5,15,0,0},
    {0,0,0,0,5,15,0,0}, {0,0,0,0,5,15,0,0}, {0,0,0,0,5,15,0,0},
    {textureLow,textureHigh,2,4,5,12,1,4}, {thickLow,thickHigh,4,7,5,12,1,3},
    {melodicLow,melodicHigh,1,1,.2f,.5f,0,.1f}, {melodicLow,melodicHigh,1,2,.4f,1.2f,1,4}
};
constexpr int firstMinorPreset=(int)std::size(presets);
const Preset& presetSettings(int program) {
    return presets[program<firstMinorPreset ? program : program-firstMinorPreset+4];
}
uint64_t presetPitches(int program,int root) {
    if (program==0) return 0;
    if (program<4) {
        const auto tonic=uint64_t{1}<<(root+(program==2 ? 0 : 12));
        return program==3 ? tonic | (tonic<<7) : tonic;
    }
    const auto& preset=presetSettings(program);
    return pentatonicPitches(root,preset.low,preset.high,program>=firstMinorPreset ? 1 : 0);
}

}
uint64_t GenerativePadProcessor::selectedPitches() const {
    return keyboards[(size_t)selectedRoot()].selected.load();
}
uint64_t GenerativePadProcessor::lockedPitches() const {
    const auto& keyboard=keyboards[(size_t)selectedRoot()];
    return keyboard.locked.load() & keyboard.selected.load();
}
void GenerativePadProcessor::copyRootMapToAll() {
    const int source=selectedRoot();
    const auto& keyboard=keyboards[(size_t)source];
    const auto selected=keyboard.selected.load();
    const auto locked=keyboard.locked.load() & selected;
    for (int key=0;key<(int)keyboards.size();++key) {
        if (key==source) continue;
        const int semitones=key-source;
        const auto transpose=[semitones](uint64_t mask) {
            return semitones<0 ? mask>>(-semitones) : (mask<<semitones) & pitchBits;
        };
        auto& target=keyboards[(size_t)key];
        target.locked.store(transpose(locked));
        target.selected.store(transpose(selected));
    }
}
void GenerativePadProcessor::togglePitch(int note) {
    if (note<generative::firstPitch || note>=generative::endPitch) return;
    const auto bit=uint64_t{1}<<(note-generative::firstPitch);
    auto& keyboard=keyboards[(size_t)selectedRoot()];
    keyboard.locked.fetch_and(~bit);
    keyboard.selected.fetch_xor(bit);
}
void GenerativePadProcessor::toggleLock(int note) {
    if (note<generative::firstPitch || note>=generative::endPitch) return;
    const auto bit=uint64_t{1}<<(note-generative::firstPitch);
    auto& keyboard=keyboards[(size_t)selectedRoot()];
    if (keyboard.selected.load() & bit) keyboard.locked.fetch_xor(bit);
}
const juce::String GenerativePadProcessor::getProgramName(int index) {
    return index>=0 && index<getNumPrograms() ? juce::String(presetNames[index]) : juce::String{};
}
void GenerativePadProcessor::setCurrentProgram(int index) {
    static_assert(std::size(presetNames)==std::size(presets)*2-4);
    if (index<0 || index>=getNumPrograms()) return;
    currentProgram.store(index);
    const auto& preset=presetSettings(index);
    for (size_t key=0;key<keyboards.size();++key) {
        const auto pitches=presetPitches(index,(int)key);
        keyboards[key].locked.store(index<4 ? pitches : 0);
        keyboards[key].selected.store(pitches);
    }
    auto set=[&](int id,float value) {
        auto* parameter=parameters.getParameter(ids[id]);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        parameter->endChangeGesture();
    };
    const bool synced=values[sync]->load()>.5f;
    auto presetTime=[&](double seconds,bool space) {
        if (!synced) return (float)seconds;
        const double beats=seconds*2;
        if (space && beats<1.0/6) return 0.f;
        int nearest=0;
        for (int i=1;i<generative::divisionCount;++i)
            if (std::abs(generative::divisions[i].beats-beats)<std::abs(generative::divisions[nearest].beats-beats)) nearest=i;
        return space ? 60.f*(float)(nearest+1)/(float)generative::divisionCount
                     : .1f+59.9f*(float)nearest/(float)(generative::divisionCount-1);
    };
    set(movementMin,presetTime(preset.durationMin,false)); set(movementMax,presetTime(preset.durationMax,false));
    set(spaceMin,presetTime(preset.restMin,true)); set(spaceMax,presetTime(preset.restMax,true));
    set(densityMin,(float)preset.densityMin); set(densityMax,(float)preset.densityMax);
}
generative::Settings GenerativePadProcessor::settings() const {
    auto v=[&](int id) { return values[(size_t)id]->load(std::memory_order_relaxed); };
    generative::Settings s;
    s.channel=(int)v(channel);
    s.tonic=selectedRoot();
    const auto& keyboard=keyboards[(size_t)s.tonic];
    s.pitches=keyboard.selected.load();
    s.locked=keyboard.locked.load() & s.pitches;
    s.sync=v(sync)>.5f;
    s.chordMovement=v(chordMovement)>.5f;
    s.jumpBias=v(jumpBias)*.01;
    s.fadeIn=v(fadeIn);
    const auto velocity=std::minmax({v(velocityMin),v(velocityMax)});
    s.velocityMin=(int)velocity.first;
    s.velocityMax=(int)velocity.second;
    const auto space=std::minmax({v(spaceMin),v(spaceMax)});
    s.spaceMin=space.first; s.spaceMax=space.second;
    s.seed=0;
    const auto movement=std::minmax({v(movementMin),v(movementMax)});
    const auto density=std::minmax({v(densityMin),v(densityMax)});
    s.movementMin=movement.first; s.movementMax=movement.second;
    s.densityMin=(int)density.first; s.densityMax=(int)density.second;
    modulation.readInto(s);
    return s;
}
void GenerativePadProcessor::prepareToPlay(double rate,int) {
    incoming.ensureSize(65536);
    playback.prepare(rate); engine.prepare(rate);
}
void GenerativePadProcessor::releaseResources() {
    // No MIDI output is available here. Retain ownership for targeted offs on the next callback.
    engine.requestReset();
    playback.reset();
    running.store(false);
}
void GenerativePadProcessor::processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) { process(audio,midi,false); }
void GenerativePadProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) { process(audio,midi,true); }
void GenerativePadProcessor::process(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi,bool bypassed) {
    juce::ScopedNoDenormals noDenormals;
    const int frames=audio.getNumSamples();
    if (frames<=0) return;
    const bool transport=values[mode]->load()<.5f;
    const auto host=playback.read(*this,transport,frames);
    hostPositionAvailable.store(host.available,std::memory_order_relaxed);
    if (resetRequested.exchange(false) || host.discontinuity) engine.requestReset();
    auto config=settings();
    config.bpm=host.bpm;
    const bool passNotes=bypassed || values[passThrough]->load()>.5f;
    const bool passCC=bypassed || values[ccPassThrough]->load()>.5f;
    const bool listenTonic=!bypassed && values[tonicFromMidi]->load()>.5f;
    const int inputChannel=(int)values[tonicChannel]->load();
    const int inputOctave=(int)values[tonicOctave]->load();
    const bool consume=values[consumeTonic]->load()>.5f;
    incoming.clear();
    // shortcut: MIDI beyond the 64 KiB reserve may allocate; use a native streaming wrapper if required.
    incoming.addEvents(midi,0,-1,0);
    midi.clear();
    auto emit=[&](generative::Event e) {
        const juce::uint8 bytes[]={(juce::uint8)e.status,(juce::uint8)e.data1,(juce::uint8)e.data2};
        midi.addEvent(bytes,3,e.offset);
    };
    const bool canRun=!bypassed && playback.canRender(frames);
    const bool enabled=canRun && (transport ? host.playing:values[run]->load()>.5f);
    const bool holdFadeOnStop=transport && !host.playing && !bypassed;
    int cursor=0;
    engine.process(0,0,config,enabled,emit,holdFadeOnStop);
    for (const auto metadata:incoming) {
        const int status=metadata.data[0];
        const int type=status&0xf0;
        const int midiChannel=(status&15)+1;
        const bool shortMessage=metadata.numBytes==3;
        const int pitch=shortMessage ? metadata.data[1] : 0;
        const int velocity=shortMessage ? metadata.data[2] : 0;
        const bool note=shortMessage && pitch<128 && (type==0x80 || type==0x90);
        const bool noteOn=note && type==0x90 && velocity>0;
        const bool trigger=noteOn && listenTonic
            && (inputChannel==0 || inputChannel==midiChannel)
            && (inputOctave==0 || inputOctave==pitch/12+1);
        const bool trackedRelease=shortMessage && engine.isInputRelease(status,pitch,velocity);
        bool pass=type==0xb0 ? passCC : passNotes;
        if (note) {
            auto& consumed=consumedTonicNotes[(size_t)(midiChannel-1)][(size_t)pitch];
            if (trigger && (consume || !pass)) {
                consumed=(uint16_t)std::min(65535,(int)consumed+1);
                pass=false;
            } else if (!noteOn && consumed>0) {
                --consumed;
                pass=false;
            }
        } else if (shortMessage && type==0xb0 && (pitch==120 || pitch==123)) {
            consumedTonicNotes[(size_t)(midiChannel-1)].fill(0);
        }
        // Preserve releases for notes or sustain already sent downstream.
        pass|=trackedRelease;
        if (!trigger && !pass) continue;
        const int at=juce::jlimit(0,frames-1,metadata.samplePosition);
        engine.process(at-cursor,cursor,config,enabled,emit,holdFadeOnStop);
        cursor=at;
        if (trigger && pitch%12!=selectedRoot()) {
            activeRoot.store(pitch%12);
            config=settings();
            config.bpm=host.bpm;
        }
        if (!pass) continue;
        if (shortMessage) engine.input(status,pitch,velocity,at,emit);
        midi.addEvent(metadata.data,metadata.numBytes,at);
    }
    engine.process(frames-cursor,cursor,config,enabled,emit,holdFadeOnStop);
    // The host owns outgoing capacity; unusually dense traffic may grow its JUCE MIDI buffer.
    running.store(engine.isRunning(),std::memory_order_relaxed);
    modulation.updateReadouts(engine);
    for (size_t i=0;i<noteVelocities.size();++i) {
        const auto& voice=engine.activeNotes()[i];
        noteVelocities[i].store(voice.pitch>=0 ? voice.velocity : 0,std::memory_order_relaxed);
    }
}
void GenerativePadProcessor::getStateInformation(juce::MemoryBlock& dest) {
    auto state=parameters.copyState(); state.setProperty("version",13,nullptr);
    const int selected=selectedRoot();
    state.getChildWithProperty("id",ids[root]).setProperty("value",selected,nullptr);
    for (size_t i=0;i<keyParameters.size();++i)
        state.getChildWithProperty("id",keyIds[i]).setProperty("value",(int)i==selected ? 1 : 0,nullptr);
    state.setProperty("program",currentProgram.load(),nullptr);
    for (size_t key=0;key<keyboards.size();++key) {
        const juce::String suffix((int)key);
        state.setProperty("pitches"+suffix,juce::String::toHexString((juce::int64)keyboards[key].selected.load()),nullptr);
        state.setProperty("locked"+suffix,juce::String::toHexString((juce::int64)keyboards[key].locked.load()),nullptr);
    }
    if (auto xml=state.createXml()) copyXmlToBinary(*xml,dest);
}
void GenerativePadProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName(parameters.state.getType().toString()))
        return;

    const int version = xml->getIntAttribute("version");
    if (version != 12 && version != 13) return;
    const auto saved = juce::ValueTree::fromXml(*xml);
    // Restore only registered parameters. Some bundled patches carry unused preset metadata.
    juce::ValueTree state(parameters.state.getType());
    for (auto child : saved)
        if (child.hasType("PARAM") && parameters.getParameter(child["id"].toString()) != nullptr)
            state.appendChild(child.createCopy(), nullptr);

    const auto rootValue = state.getChildWithProperty("id", ids[root]);
    auto manualRun = state.getChildWithProperty("id", ids[run]);
    if (!rootValue.isValid() || !manualRun.isValid())
        return;
    const int restoredRoot = juce::jlimit(0, 11, (int) rootValue["value"]);
    manualRun.setProperty("value", 0, nullptr);
    for (size_t key = 0; key < keyboards.size(); ++key) {
        const juce::String suffix((int) key);
        const auto pitches = (uint64_t) saved["pitches" + suffix].toString().getHexValue64() & pitchBits;
        const auto locked = (uint64_t) saved["locked" + suffix].toString().getHexValue64();
        keyboards[key].selected.store(pitches);
        keyboards[key].locked.store(locked & pitches);
        if (auto button = state.getChildWithProperty("id", keyIds[key]); button.isValid())
            button.setProperty("value", (int) key == restoredRoot ? 1 : 0, nullptr);
    }

    const int program = (int) saved.getProperty("program", version == 12 ? 3 : 4);
    currentProgram.store(version == 12 ? 1 + juce::jlimit(0, getNumPrograms() - 2, program)
                                       : juce::jlimit(0, getNumPrograms() - 1, program));
    const juce::ScopedValueSetter<const GenerativePadProcessor*> feedback(rootFeedback, this);
    parameters.replaceState(state);
    activeRoot.store(restoredRoot);
    resetRequested.store(true);
}
juce::AudioProcessorEditor* GenerativePadProcessor::createEditor() { return new GenerativePadEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GenerativePadProcessor(); }
