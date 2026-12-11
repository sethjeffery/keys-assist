// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativeModulationProcessor.h"
#include "../../Source/Shared/MidiControls.h"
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
    int numerator=4,denominator=4;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo position;
        position.setIsPlaying(playing);
        position.setTimeSignature(TimeSignature{numerator,denominator});
        return position;
    }
};

static void testEnvelope(modulator::Trigger trigger,bool loop) {
    using namespace modulator;
    GenerativeModulationProcessor processor;
    processor.prepareToPlay(1000,128);
    Transport transport;
    transport.numerator=6; transport.denominator=8;
    processor.setPlayHead(&transport);
    processor.setModulator(1,{});
    Modulator envelope;
    envelope.type=Type::envelope;
    envelope.envelopeLength=0;
    envelope.trigger=trigger;
    envelope.loop=loop;
    processor.setModulator(7,envelope);
    juce::AudioBuffer<float> audio(0,1000);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1,60,(juce::uint8)100),15);
    midi.addEvent(juce::MidiMessage::noteOn(2,64,(juce::uint8)100),110);
    midi.addEvent(juce::MidiMessage::noteOff(1,60),150);
    midi.addEvent(juce::MidiMessage::noteOff(2,64),200);
    midi.addEvent(juce::MidiMessage::noteOn(1,65,(juce::uint8)100),500);
    processor.processBlock(audio,midi);
    CHECK(processor.beatsPerBar.load()==6);
    CHECK(processor.currentPosition(7)>=0 && processor.currentPosition(7)<=1);
    if (!loop) CHECK(juce::approximatelyEqual(processor.currentPosition(7),1.f));
    std::vector<int> starts,ends;
    for (const auto event:midi) {
        const auto message=event.getMessage();
        if (!message.isControllerOfType(7)) continue;
        if (message.getControllerValue()==0) starts.push_back(event.samplePosition);
        if (message.getControllerValue()==127) ends.push_back(event.samplePosition);
    }
    if (loop) {
        CHECK(starts.size()>1 && starts.front()==0);
        CHECK(starts[1]>=375 && starts[1]<=380);
    } else if (trigger==Trigger::start) {
        CHECK((starts==std::vector<int>{0}));
        CHECK(ends.size()==1 && ends.front()==375);
    } else if (trigger==Trigger::firstNote) {
        CHECK((starts==std::vector<int>{15,500}));
        CHECK(ends.size()==2 && ends.back()==875);
    } else {
        CHECK((starts==std::vector<int>{15,110,500}));
        CHECK(ends.size()==2 && ends.back()==875);
    }
}

static void testDynamicBank() {
    using namespace modulator;
    GenerativeModulationProcessor processor;
    processor.prepareToPlay(1000,128);
    Transport transport;
    processor.setPlayHead(&transport);
    Modulator lfo;
    lfo.type=Type::lfo;
    lfo.trigger=Trigger::start;
    lfo.waveform=Wave::square;
    lfo.period=0;
    lfo.lfoBase=10;
    lfo.lfoRange=90;
    for (int cc:{6,7,8,9,10,12}) processor.setModulator(cc,lfo);
    CHECK(processor.moveModulator(7,119));
    CHECK(!processor.moveModulator(8,119));
    processor.setModulator(8,{});
    Modulator envelope;
    envelope.type=Type::envelope;
    envelope.trigger=Trigger::everyNote;
    envelope.loop=false;
    envelope.envelopeLength=4;
    envelope.nodes[0]={32,60};
    processor.setModulator(14,envelope);
    juce::AudioBuffer<float> audio(0,128);
    juce::MidiBuffer midi;
    processor.processBlock(audio,midi);
    int low=-1,high=-1;
    for (const auto event:midi) {
        const auto message=event.getMessage();
        CHECK(!message.isControllerOfType(7) && !message.isControllerOfType(8));
        if (!message.isControllerOfType(119)) continue;
        if (message.getControllerValue()==10 && low<0) low=event.samplePosition;
        if (message.getControllerValue()==100 && high<0) high=event.samplePosition;
    }
    CHECK(low==0 && high>=50 && high<=55);
    CHECK(processor.currentValue(12)>=0 && processor.currentValue(10)>=0);

    juce::MemoryBlock state;
    processor.getStateInformation(state);
    GenerativeModulationProcessor restored;
    restored.setStateInformation(state.getData(),(int)state.getSize());
    const auto bank=restored.modulators();
    CHECK(bank[119].type==Type::lfo && bank[119].waveform==Wave::square);
    CHECK(bank[7].type==Type::absent && bank[8].type==Type::absent);
    CHECK(bank[14].type==Type::envelope && bank[14].trigger==Trigger::everyNote && !bank[14].loop);
    CHECK(bank[14].envelopeLength==4 && bank[14].nodes[0].tick==32 && bank[14].nodes[0].value==60);

    auto legacy=juce::AudioProcessor::getXmlFromBinary(state.getData(),(int)state.getSize());
    auto* legacyEntry=legacy->getChildByName("Modulators")->getChildByAttribute("cc","119");
    CHECK(legacyEntry);
    legacyEntry->removeAttribute("lfoBase");
    legacyEntry->removeAttribute("lfoRange");
    legacyEntry->setAttribute("invert",1);
    legacyEntry->removeAttribute("valueBase");
    legacyEntry->removeAttribute("valueVariation");
    legacyEntry->setAttribute("min",10);
    legacyEntry->setAttribute("max",101);
    juce::AudioProcessor::copyXmlToBinary(*legacy,state);
    restored.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(restored.modulators()[119].value.base==55.5 && restored.modulators()[119].value.amount==45.5);

    CHECK(restored.modulators()[119].lfoBase==101 && restored.modulators()[119].lfoRange==-91);

    legacy->removeChildElement(legacy->getChildByName("Modulators"),true);
    auto param=[&](const char* id,int value) {
        auto* item=legacy->createNewChildElement("PARAM");
        item->setAttribute("id",id);
        item->setAttribute("value",value);
    };
    param("sync",1);
    param("lfo2_enabled",1); param("lfo2_cc",11); param("lfo2_valueMin",66);
    juce::AudioProcessor::copyXmlToBinary(*legacy,state);
    restored.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(restored.modulators()[11].type==Type::random && restored.modulators()[11].value.base==96.5 &&
          restored.modulators()[11].value.amount==30.5 && restored.modulators()[11].randomSync);
    CHECK(restored.modulators()[1].type==Type::absent);
}

static void testLfoControls() {
    using namespace modulator;
    GenerativeModulationProcessor processor;
    processor.prepareToPlay(1000,128);
    Transport transport;
    processor.setPlayHead(&transport);
    Modulator lfo;
    lfo.type=Type::lfo;
    lfo.trigger=Trigger::start;
    lfo.waveform=Wave::square;
    lfo.period=0;
    lfo.lfoSync=true;
    lfo.phaseDegrees=90;
    lfo.lfoBase=100;
    lfo.lfoRange=-90;
    processor.setModulator(1,lfo);
    juce::AudioBuffer<float> audio(0,70);
    juce::MidiBuffer midi;
    processor.processBlock(audio,midi);
    std::vector<std::pair<int,int>> values;
    for (auto event:midi) if (const auto message=event.getMessage();message.isControllerOfType(1))
        values.emplace_back(event.samplePosition,message.getControllerValue());
    CHECK((values==std::vector<std::pair<int,int>>{{0,100},{45,10}}));

    juce::MemoryBlock state;
    processor.getStateInformation(state);
    GenerativeModulationProcessor restored;
    restored.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(restored.modulators()[1].lfoSync && restored.modulators()[1].lfoRange==-90);
    CHECK(restored.modulators()[1].phaseDegrees==90);
}

static void testLfoTrigger(modulator::Trigger trigger) {
    using namespace modulator;
    GenerativeModulationProcessor processor;
    processor.prepareToPlay(1000,125);
    Modulator lfo;
    lfo.type=Type::lfo;
    lfo.waveform=Wave::saw;
    lfo.period=0;
    lfo.trigger=trigger;
    processor.setModulator(1,lfo);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio(0,125);
    processor.processBlock(audio,midi);
    CHECK(midi.isEmpty() && processor.currentPosition(1)<0);
    midi.addEvent(juce::MidiMessage::noteOn(1,60,(juce::uint8)100),20);
    midi.addEvent(juce::MidiMessage::noteOn(1,64,(juce::uint8)100),55);
    midi.addEvent(juce::MidiMessage::noteOff(1,60),75);
    midi.addEvent(juce::MidiMessage::noteOff(1,64),80);
    midi.addEvent(juce::MidiMessage::noteOn(1,67,(juce::uint8)100),100);
    processor.processBlock(audio,midi);
    std::vector<int> starts;
    for (const auto event:midi)
        if (const auto message=event.getMessage();message.isControllerOfType(1) && message.getControllerValue()==0)
            starts.push_back(event.samplePosition);
    if (trigger==Trigger::firstNote) CHECK((starts==std::vector<int>{20,100}));
    else CHECK((starts==std::vector<int>{20,55,100}));
    CHECK(juce::approximatelyEqual(processor.currentPosition(1),.25f));
    midi.clear();
    processor.processBlock(audio,midi);
    CHECK(juce::approximatelyEqual(processor.currentPosition(1),.5f));
}

static void testHostStart() {
    using namespace modulator;
    GenerativeModulationProcessor processor;
    processor.prepareToPlay(1000,25);
    Transport transport;
    transport.playing=false;
    processor.setPlayHead(&transport);
    Modulator lfo;
    lfo.type=Type::lfo;
    lfo.trigger=Trigger::start;
    lfo.waveform=Wave::saw;
    lfo.period=0;
    processor.setModulator(1,lfo);
    juce::AudioBuffer<float> audio(0,25);
    juce::MidiBuffer midi;
    auto process=[&] { midi.clear(); processor.processBlock(audio,midi); };
    process();
    CHECK(midi.isEmpty() && processor.currentPosition(1)<0);
    transport.playing=true;
    process();
    CHECK(midi.getNumEvents()>1 && juce::approximatelyEqual(processor.currentPosition(1),.25f));
    transport.playing=false;
    process();
    CHECK(juce::approximatelyEqual(processor.currentPosition(1),.5f));
    transport.playing=true;
    process();
    CHECK(juce::approximatelyEqual(processor.currentPosition(1),.25f));
}

static void testEditor() {
    GenerativeModulationProcessor processor;
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditorIfNeeded());
    CHECK(editor && editor->getWidth()>0);
    juce::TextButton *add=nullptr,*remove=nullptr;
    juce::ToggleButton* randomSync=nullptr;
    juce::ComboBox *trigger=nullptr,*length=nullptr;
    juce::Slider *current=nullptr,*period=nullptr;
    juce::ToggleButton* lfoSync=nullptr;
    std::array<juce::Button*,4> waves{};
    juce::Component* graph=nullptr;
    std::function<void(juce::Component&)> collect=[&](auto& component) {
        if (auto* toggle=dynamic_cast<juce::ToggleButton*>(&component);toggle && toggle->getTooltip().contains("this Random")) randomSync=toggle;
        for (size_t i=0;i<waves.size();++i)
            if (component.getTitle()==modulator::waveNames[i]) waves[i]=dynamic_cast<juce::Button*>(&component);
        if (component.getTitle()=="LFO cycle length") period=dynamic_cast<juce::Slider*>(&component);
        if (component.getTitle()=="LFO Tempo Sync") lfoSync=dynamic_cast<juce::ToggleButton*>(&component);
        CHECK(component.getTitle()!="LFO Phase");
        if (component.getTitle()=="Add modulator") add=dynamic_cast<juce::TextButton*>(&component);
        if (component.getTitle()=="Remove selected modulator") remove=dynamic_cast<juce::TextButton*>(&component);
        if (component.getTitle()=="Trigger") trigger=dynamic_cast<juce::ComboBox*>(&component);
        if (component.getTitle()=="Envelope length") length=dynamic_cast<juce::ComboBox*>(&component);
        if (component.getTitle()=="Current MIDI CC value (read only)") current=dynamic_cast<juce::Slider*>(&component);
        if (component.getComponentID()=="modulatorGraph") graph=&component;
        for(auto* child:component.getChildren()) collect(*child);
    };
    collect(*editor);
    CHECK(add && remove && trigger && length && graph && current && randomSync);
    CHECK(!editor->findChildWithID("playStop"));
    randomSync->setToggleState(true,juce::sendNotificationSync);
    CHECK(processor.modulators()[1].randomSync);
    auto* panel=add->getParentComponent();
    auto* random=dynamic_cast<juce::Button*>(panel->findChildWithID("modulatorType1"));
    auto* lfo=dynamic_cast<juce::Button*>(panel->findChildWithID("modulatorType2"));
    auto* envelope=dynamic_cast<juce::Button*>(panel->findChildWithID("modulatorType3"));
    CHECK(random && lfo && envelope && random->getToggleState());
    CHECK(current->isVisible());
    auto* help=dynamic_cast<juce::Button*>(editor->findChildWithID("help"));
    CHECK(help && add->getParentComponent()->isVisible());
    help->setToggleState(true,juce::sendNotificationSync);
    CHECK(!add->getParentComponent()->isVisible());
    help->setToggleState(false,juce::sendNotificationSync);
    CHECK(add->getParentComponent()->isVisible());
    add->onClick();
    CHECK(processor.modulators()[2].type==modulator::Type::random);
    CHECK(!processor.modulators()[2].randomSync);
    CHECK(processor.modulators()[2].value.base==63.5 && processor.modulators()[2].value.amount==63.5);
    lfo->onClick();
    CHECK(lfo->getToggleState() && !random->getToggleState());
    CHECK(trigger->isVisible() && !current->isVisible());
    CHECK(processor.modulators()[2].type==modulator::Type::lfo && graph->isVisible());
    CHECK(editor->createComponentSnapshot(editor->getLocalBounds()).isValid());
    auto mouse=[&](float x,float y) {
        const auto time=juce::Time::getCurrentTime();
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),{x,y},
            juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,graph,graph,time,{x,y},time,1,false);
    };
    CHECK(trigger->getSelectedId()==2 && period && lfoSync);
    CHECK(period->getY()==trigger->getY() && lfoSync->getY()==trigger->getY());
    for (auto* wave:waves) CHECK(wave && wave->isVisible() && wave->getY()==trigger->getY());
    CHECK(waves[0]->getToggleState());
    waves[3]->setToggleState(true,juce::sendNotificationSync);
    CHECK(!waves[0]->getToggleState() && processor.modulators()[2].waveform==modulator::Wave::square);
    const float lfoBottom=graph->getHeight()-18.f;
    const float middle=lfoBottom-(lfoBottom-18.f)*64.f/127;
    const float centre=graph->getWidth()*.5f;
    const float quarter=(graph->getWidth()-60.f)*.25f;
    graph->mouseDown(mouse(centre,lfoBottom));
    graph->mouseDrag(mouse(centre,middle+3));
    CHECK(processor.modulators()[2].lfoBase==64);

    graph->mouseDown(mouse(centre,middle));
    graph->mouseDrag(mouse(centre-quarter,middle));
    CHECK(processor.modulators()[2].phaseDegrees==90 && processor.modulators()[2].lfoBase==64);
    CHECK(processor.modulators()[2].lfoRange==127);
    graph->mouseDown(mouse(centre-quarter,middle));
    graph->mouseDrag(mouse(centre+3,middle));
    CHECK(processor.modulators()[2].phaseDegrees==0 && processor.modulators()[2].lfoBase==64);

    graph->mouseDown(mouse(centre,18));
    graph->mouseDrag(mouse(centre+quarter,18));
    CHECK(processor.modulators()[2].phaseDegrees==270);
    CHECK(processor.modulators()[2].lfoRange==127);
    graph->mouseDown(mouse(centre+quarter,middle));
    graph->mouseDrag(mouse(centre+quarter,lfoBottom));
    CHECK(processor.modulators()[2].phaseDegrees==270 && processor.modulators()[2].lfoBase==0);
    graph->mouseDown(mouse(centre+quarter,lfoBottom));
    graph->mouseDrag(mouse(centre+quarter,middle));
    CHECK(processor.modulators()[2].lfoBase==64);

    graph->mouseDown(mouse(centre+quarter,18));
    graph->mouseDrag(mouse(centre+quarter,lfoBottom));
    CHECK(processor.modulators()[2].phaseDegrees==270 && processor.modulators()[2].lfoRange==-64);
    graph->mouseDown(mouse(centre+quarter,lfoBottom));
    graph->mouseDrag(mouse(centre+3,middle+2));
    CHECK(processor.modulators()[2].phaseDegrees==0 && processor.modulators()[2].lfoRange==0);

    // The blue handle remains draggable when both handles coincide.
    graph->mouseDown(mouse(centre,middle));
    graph->mouseDrag(mouse(centre-quarter,middle));
    CHECK(processor.modulators()[2].phaseDegrees==90 && processor.modulators()[2].lfoBase==64);
    envelope->onClick();
    CHECK(envelope->getToggleState() && !lfo->getToggleState());
    CHECK(processor.modulators()[2].type==modulator::Type::envelope && graph->isVisible());
    length->setSelectedId(6,juce::sendNotificationSync);
    CHECK(processor.modulators()[2].envelopeLength==5);
    CHECK(editor->createComponentSnapshot(editor->getLocalBounds()).isValid());
    graph->mouseDown(mouse(200,70));
    CHECK(processor.modulators()[2].nodeCount==3);
    const auto node=processor.modulators()[2].nodes[1];
    graph->mouseDrag(mouse(235,100));
    CHECK(processor.modulators()[2].nodes[1].tick>node.tick);
    CHECK(processor.modulators()[2].nodes[1].value<node.value);
    const float beatX=30.f+(graph->getWidth()-60.f)*.5f;
    graph->mouseDrag(mouse(beatX+2,43));
    CHECK(processor.modulators()[2].nodes[1].tick==modulator::envelopeTicks/2);
    CHECK(processor.modulators()[2].nodes[1].value==127);
    CHECK(graph->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey)));
    CHECK(processor.modulators()[2].nodeCount==2);
    remove->onClick();
    CHECK(processor.modulators()[2].type==modulator::Type::absent);
}

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    CHECK(keys_assist::controllerLabel(1)=="CC 1 - Mod Wheel");
    CHECK(keys_assist::controllerLabel(33)=="CC 33 - Modulation Wheel LSB");
    CHECK(keys_assist::controllerLabel(64)=="CC 64 - Sustain");
    testDynamicBank();
    testLfoControls();
    testLfoTrigger(modulator::Trigger::firstNote);
    testLfoTrigger(modulator::Trigger::everyNote);
    testEditor();
    testHostStart();
    for (auto trigger:{modulator::Trigger::start,modulator::Trigger::firstNote,modulator::Trigger::everyNote})
        testEnvelope(trigger,false);
    testEnvelope(modulator::Trigger::start,true);
    GenerativeModulationProcessor processor;
    processor.prepareToPlay(1000,128);
    juce::AudioBuffer<float> audio(0,128);
    juce::MidiBuffer midi;
    set(processor,"channel",3);
    set(processor,"ccPassThrough",0);
    const auto defaults=processor.modulators();
    for (int cc=0;cc<modulator::controllerCount;++cc)
        CHECK(defaults[(size_t)cc].type==(cc==1 ? modulator::Type::random : modulator::Type::absent));
    auto fixed=defaults[1];
    fixed.value={80,0};
    processor.setModulator(1,fixed);
    auto addInput=[&] {
        midi.clear();
        midi.addEvent(juce::MidiMessage::noteOn(2,60,(juce::uint8)100),10);
        midi.addEvent(juce::MidiMessage::controllerEvent(2,7,100),20);
    };
    addInput();
    processor.processBlock(audio,midi);
    CHECK(processor.running.load() && processor.currentValue(1)==80);
    int notes=0;
    bool modulation=false;
    const auto start=*midi.begin();
    CHECK(start.samplePosition==0 && start.getMessage().isControllerOfType(1));
    CHECK(start.getMessage().getControllerValue()==80 && start.getMessage().getChannel()==3);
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
    CHECK(!processor.running.load() && processor.currentValue(1)==-1);
    bool inputCC=false;
    for (auto event:midi)
        inputCC|=event.getMessage().isControllerOfType(7) && event.samplePosition==20;
    CHECK(inputCC);

    juce::MemoryBlock state;
    processor.getStateInformation(state);
    GenerativeModulationProcessor restored;
    restored.setStateInformation(state.getData(),(int)state.getSize());
    CHECK(!restored.parameters.getParameter("run") && !restored.parameters.getParameter("mode"));
    CHECK(restored.parameters.getRawParameterValue("channel")->load()==3);
    CHECK(restored.modulators()[1].type==modulator::Type::random && restored.modulators()[1].value.base==80 &&
          restored.modulators()[1].value.amount==0);
    CHECK(!restored.parameters.getParameter("fadeIn") && !restored.parameters.getParameter("sync"));
}
