// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativeModulationProcessor.h"
#include "../Shared/MidiControls.h"
#include <random>

GenerativeModulationProcessor::GenerativeModulationProcessor()
    : AudioProcessor(BusesProperties()), parameters(*this,nullptr,"GenerativeModulation",createParameters())
{
    engine.seedStarts((int)(std::random_device{}() & 0x7fffffffu));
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
    keys_assist::ModulationParameters::addTo(layout);
    return layout;
}

void GenerativeModulationProcessor::prepareToPlay(double rate,int)
{
    incoming.ensureSize(65536);
    playback.prepare(rate);
    engine.prepare(rate);
}

void GenerativeModulationProcessor::releaseResources()
{
    engine.requestReset();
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

void GenerativeModulationProcessor::process(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi,bool bypassed)
{
    audio.clear();
    const int frames=audio.getNumSamples();
    auto read=[&](Parameter id) { return values[id]->load(std::memory_order_relaxed); };
    const bool transport=read(mode)<.5f;
    const auto host=playback.read(*this,transport,frames);
    if (resetRequested.exchange(false) || host.discontinuity) engine.requestReset();
    generative::Settings settings;
    settings.channel=(int)read(channel);
    settings.sync=read(sync)>.5f;
    settings.fadeIn=read(fadeIn);
    settings.bpm=host.bpm;
    settings.seed=0;
    modulation.readInto(settings);

    const bool enabled=!bypassed && playback.canRender(frames) && (transport ? host.playing : read(run)>.5f);
    const bool holdFadeOnStop=transport && !host.playing && !bypassed;
    const bool passCCs=bypassed || read(passCC)>.5f;
    incoming.clear();
    incoming.addEvents(midi,0,-1,0);
    midi.clear();
    engine.process(frames,0,settings,enabled,[&](generative::Event event) {
        const juce::uint8 bytes[]={(juce::uint8)event.status,(juce::uint8)event.data1,(juce::uint8)event.data2};
        midi.addEvent(bytes,3,event.offset);
    },holdFadeOnStop);
    for (const auto message:incoming)
        if (passCCs || (message.data[0] & 0xf0)!=0xb0)
            midi.addEvent(message.data,message.numBytes,message.samplePosition);
    modulation.updateReadouts(engine);
    running.store(engine.isRunning(),std::memory_order_relaxed);
}

void GenerativeModulationProcessor::getStateInformation(juce::MemoryBlock& data)
{
    copyXmlToBinary(*parameters.copyState().createXml(),data);
}

void GenerativeModulationProcessor::setStateInformation(const void* data,int size)
{
    const auto xml=getXmlFromBinary(data,size);
    if (!xml || !xml->hasTagName(parameters.state.getType().toString())) return;
    auto state=juce::ValueTree::fromXml(*xml);
    auto manualRun=state.getChildWithProperty("id",ids[run]);
    if (!manualRun.isValid()) return;
    manualRun.setProperty("value",0,nullptr);
    parameters.replaceState(state);
    resetRequested.store(true);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GenerativeModulationProcessor(); }
