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
        addAndMakeVisible(play);
        addAndMakeVisible(help);
        tabs.addTab("Modulation",tabContentColour,&modulationHelp,false);
        tabs.addTab("Global",tabContentColour,&globalHelp,false);
        addAndMakeVisible(tabs);
        for (auto* component : std::initializer_list<juce::Component*>{&modeLabel,&mode,&run,&passCC,&channelLabel,&channel,&sync})
            global.addAndMakeVisible(component);
        mode.addItem("Transport",1);
        mode.addItem("Manual",2);
        mode.setTitle("Playback Mode");
        channel.setTitle("Output MIDI Channel");
        channel.setSliderStyle(juce::Slider::IncDecButtons);
        channel.setTextBoxStyle(juce::Slider::TextBoxLeft,false,52,24);
        sync.setTooltip("Use host tempo for Random modulator timings. Falls back to 120 BPM.");
        modeAttachment=std::make_unique<State::ComboBoxAttachment>(p.parameters,"mode",mode);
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
        play.layout(getWidth()-44);
        help.layout(getWidth());
        tabs.setBounds(12,72,776,getHeight()-85);
        constexpr int left=GlobalPanel::playbackX, right=GlobalPanel::midiX, top=GlobalPanel::topPadding;
        GlobalPanel::field(modeLabel,mode,left,top+50,210);
        run.setBounds(left+226,top+72,94,32);
        fade.layout(left,top+126);
        sync.setBounds(left,top+200,180,32);
        GlobalPanel::stepper(channelLabel,channel,right,top+50);
        passCC.setBounds(right,top+124,320,30);
    }

private:
    void timerCallback() override
    {
        const bool manual=modulationProcessor.parameters.getRawParameterValue("mode")->load()>.5f;
        const bool running=modulationProcessor.running.load();
        run.setVisible(manual);
        play.update(manual,manual ? run.getToggleState() : running,running);
        modulation.update(sync.getToggleState());
    }

    using State=juce::AudioProcessorValueTreeState;
    GenerativeModulationProcessor& modulationProcessor;
    PluginTabLook look;
    PlaybackButton play;
    ModulatorPanel modulation{modulationProcessor};
    GlobalPanel global;
    keys_assist::FadeInControl fade{global,modulationProcessor.parameters};
    HelpPage modulationHelp{modulation,{
        {"Modulators","Use + to add a modulator. Select a row to edit it or choose Remove to delete it."},
        {"MIDI CC","Choose the controller to send, then select Random, LFO, or Envelope."},
        {"Random","Glides between random targets. Set the value, wait, and glide ranges. The white slider shows the latest CC value."},
        {"LFO","Repeats a waveform. Set its length and value range. Sync follows host tempo, Phase shifts the cycle, and Invert flips it vertically."},
        {"Envelope","Click to add a node. Drag to move it. Use Delete or right-click to remove a node."},
        {"Envelope Length and Loop","Set the length in bars using the host meter. Loop repeats the curve after it has been triggered."},
        {"Trigger","For LFO and Envelope, Start follows playback. First note starts when the held-note count goes from zero to one. Every note restarts on each note-on."}
    }};
    HelpPage globalHelp{global,{
        {"Playback Mode","Follow the host transport or start and stop manually with Run or Play."},
        {"Fade In","Ramps MIDI expression (CC11) from zero when playback starts."},
        {"Random Tempo Sync","Sets Random wait and glide ranges in beats using host tempo."},
        {"Output MIDI Channel","Select the channel for generated controller messages."},
        {"Pass MIDI CC","Forward incoming controller messages. Incoming notes always pass through."}
    }};
    HelpButton help{[this](bool showing) {
        modulationHelp.showHelp(showing);
        globalHelp.showHelp(showing);
    }};
    PluginTabs tabs;
    juce::Label modeLabel{"","Playback Mode"}, channelLabel{"","Output MIDI Channel"};
    juce::ComboBox mode;
    juce::Slider channel;
    juce::ToggleButton run{"Run"}, passCC{"Pass MIDI CC"}, sync{"Random Tempo Sync"};
    juce::TooltipWindow tooltips{this};
    std::unique_ptr<State::ComboBoxAttachment> modeAttachment;
    std::unique_ptr<State::SliderAttachment> channelAttachment;
    State::ButtonAttachment runAttachment{modulationProcessor.parameters,"run",run};
    State::ButtonAttachment playAttachment{modulationProcessor.parameters,"run",play};
    State::ButtonAttachment ccAttachment{modulationProcessor.parameters,"ccPassThrough",passCC};
    State::ButtonAttachment syncAttachment{modulationProcessor.parameters,"sync",sync};
};
}

juce::AudioProcessorEditor* GenerativeModulationProcessor::createEditor() { return new GenerativeModulationEditor(*this); }
