// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativeModulationProcessor.h"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAILED line %d: %s\n",__LINE__,#x); std::exit(1); } } while(false)

static void set(GenerativeModulationProcessor& processor,const char* id,float value) {
    auto* parameter=processor.parameters.getParameter(id);
    CHECK(parameter);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

struct Transport : juce::AudioPlayHead {
    bool playing=true;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo position;
        position.setIsPlaying(playing);
        return position;
    }
};

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    GenerativeModulationProcessor processor;
    processor.prepareToPlay(1000,128);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditorIfNeeded());
    CHECK(editor && editor->getWidth()>0);
    juce::AudioBuffer<float> audio(0,128);
    juce::MidiBuffer midi;
    set(processor,"mode",1);
    set(processor,"run",1);
    set(processor,"channel",3);
    set(processor,"ccPassThrough",0);
    set(processor,"lfo1_enabled",1);
    set(processor,"lfo1_valueMin",80);
    set(processor,"lfo1_valueMax",80);
    set(processor,"fadeIn",.2f);
    auto addInput=[&] {
        midi.clear();
        midi.addEvent(juce::MidiMessage::noteOn(2,60,(juce::uint8)100),10);
        midi.addEvent(juce::MidiMessage::controllerEvent(2,7,100),20);
    };
    addInput();
    processor.processBlock(audio,midi);
    CHECK(processor.running.load() && processor.modulation.current[0].load()==80);
    int notes=0;
    bool modulation=false;
    const auto start=*midi.begin();
    CHECK(start.samplePosition==0 && start.getMessage().isControllerOfType(11));
    CHECK(start.getMessage().getControllerValue()==0 && start.getMessage().getChannel()==3);
    for (const auto event:midi) {
        const auto message=event.getMessage();
        CHECK(!message.isControllerOfType(7));
        if (message.isNoteOn()) {
            ++notes;
            CHECK(message.getChannel()==2 && event.samplePosition==10);
        }
        if (message.isControllerOfType(1))
            modulation|=message.getControllerValue()==80 && message.getChannel()==3;
    }
    CHECK(notes==1 && modulation);
    addInput();
    processor.processBlockBypassed(audio,midi);
    CHECK(!processor.running.load() && processor.modulation.current[0].load()==-1);
    bool inputCC=false;
    for (auto event:midi)
        inputCC|=event.getMessage().isControllerOfType(7) && event.samplePosition==20;
    CHECK(inputCC);

    Transport transport;
    processor.setPlayHead(&transport);
    set(processor,"mode",0);
    midi.clear();
    processor.processBlock(audio,midi);
    CHECK(processor.running.load());
    transport.playing=false;
    midi.clear();
    processor.processBlock(audio,midi);
    CHECK(!processor.running.load());
    for (const auto event:midi) CHECK(!event.getMessage().isControllerOfType(11));
    transport.playing=true;
    midi.clear();
    processor.processBlock(audio,midi);
    CHECK(processor.running.load() && !midi.isEmpty());
    const auto resumed=*midi.begin();
    CHECK(resumed.samplePosition==0 && resumed.getMessage().isControllerOfType(11));
    CHECK(resumed.getMessage().getControllerValue()==0);

    juce::MemoryBlock state;
    processor.getStateInformation(state);
    GenerativeModulationProcessor restored;
    restored.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(restored.parameters.getRawParameterValue("run")->load()==0);
    CHECK(restored.parameters.getRawParameterValue("channel")->load()==3);
    CHECK(restored.parameters.getRawParameterValue("lfo1_enabled")->load()==1);
    CHECK(std::abs(restored.parameters.getRawParameterValue("fadeIn")->load()-.2f)<.001f);
}
