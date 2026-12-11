// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativeModulationProcessor.h"
#include "ModulatorPanel.h"

namespace {
class GenerativeModulationEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit GenerativeModulationEditor(GenerativeModulationProcessor& p)
        : AudioProcessorEditor(p), modulationProcessor(p)
    {
        const juce::Colour accent{0xff43c6b1};
        look.setColour(juce::Slider::thumbColourId,accent);
        look.setColour(juce::ToggleButton::tickColourId,accent);
        setLookAndFeel(&look);
        addAndMakeVisible(help);
        tabs.addTab("Modulation",tabContentColour,&modulationHelp,false);
        tabs.addTab("Global",tabContentColour,&globalHelp,false);
        addAndMakeVisible(tabs);
        for (auto* component : std::initializer_list<juce::Component*>{&passCC,&channelLabel,&channel})
            global.addAndMakeVisible(component);
        channel.setTitle("Output MIDI Channel");
        channel.setSliderStyle(juce::Slider::IncDecButtons);
        channel.setTextBoxStyle(juce::Slider::TextBoxLeft,false,52,24);
        channelAttachment=std::make_unique<State::SliderAttachment>(p.parameters,"channel",channel);
        setSize(800,524);
        timerCallback();
        startTimerHz(30);
    }

    ~GenerativeModulationEditor() override { stopTimer(); setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(pluginBackground);
        drawPluginTitle(g,modulationProcessor.getName(),getWidth());
    }

    void resized() override
    {
        help.layout(getWidth());
        tabs.setBounds(12,72,776,getHeight()-85);
        constexpr int left=GlobalPanel::playbackX, top=GlobalPanel::topPadding;
        GlobalPanel::stepper(channelLabel,channel,left,top+50);
        passCC.setBounds(left,top+124,320,30);
    }

private:
    void timerCallback() override
    {
        modulation.update();
    }

    using State=juce::AudioProcessorValueTreeState;
    GenerativeModulationProcessor& modulationProcessor;
    PluginTabLook look;
    ModulatorPanel modulation{modulationProcessor};
    GlobalPanel global;
    HelpPage modulationHelp{modulation,{
        {"Modulators","Use + to add a modulator. Select a row to edit it or choose Remove to delete it."},
        {"MIDI CC","Choose the controller to send, then select Random, LFO, or Envelope."},
        {"Random","Glides between random targets. Set the value, wait, and glide ranges. Sync fixes timing to musical divisions. The white slider shows the latest CC value."},
        {"LFO","Repeats a waveform. Drag the white handle vertically for base value and the blue handle vertically for range. Drag either handle horizontally for phase. Sync follows host tempo."},
        {"Envelope","Click to add a node. Drag to move it. Use Delete or right-click to remove a node."},
        {"Envelope Length and Loop","Set the length in bars using the host meter. Loop repeats the curve after it has been triggered."},
        {"Trigger","For LFO and Envelope, Start retriggers when the host transport starts. First note starts when the held-note count goes from zero to one. Every note restarts on each note-on."}
    }};
    HelpPage globalHelp{global,{
        {"Output MIDI Channel","Select the channel for generated controller messages."},
        {"Pass MIDI CC","Forward incoming controller messages. Incoming notes always pass through."}
    }};
    HelpButton help{[this](bool showing) {
        modulationHelp.showHelp(showing);
        globalHelp.showHelp(showing);
    }};
    PluginTabs tabs;
    juce::Label channelLabel{"","Output MIDI Channel"};
    juce::Slider channel;
    juce::ToggleButton passCC{"Pass MIDI CC"};
    juce::TooltipWindow tooltips{this};
    std::unique_ptr<State::SliderAttachment> channelAttachment;
    State::ButtonAttachment ccAttachment{modulationProcessor.parameters,"ccPassThrough",passCC};
};
}

juce::AudioProcessorEditor* GenerativeModulationProcessor::createEditor() { return new GenerativeModulationEditor(*this); }
