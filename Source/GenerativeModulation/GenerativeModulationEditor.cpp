// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativeModulationProcessor.h"
#include "../Shared/ModulationPanel.h"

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
        tabs.addTab("Modulation",tabContentColour,&modulation,false);
        tabs.addTab("Global",tabContentColour,&global,false);
        addAndMakeVisible(tabs);
        for (auto* component : std::initializer_list<juce::Component*>{&modeLabel,&mode,&run,&passCC,&channelLabel,&channel,&sync})
            global.addAndMakeVisible(component);
        mode.addItem("Transport",1);
        mode.addItem("Manual",2);
        mode.setTitle("Playback Mode");
        channel.setTitle("Output MIDI Channel");
        channel.setSliderStyle(juce::Slider::IncDecButtons);
        channel.setTextBoxStyle(juce::Slider::TextBoxLeft,false,52,24);
        sync.setTooltip("Use host tempo for modulator timings. Falls back to 120 BPM.");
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
        play.layout(getWidth());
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
    keys_assist::ModulationPanel modulation{modulationProcessor.parameters,modulationProcessor.modulation};
    GlobalPanel global;
    keys_assist::FadeInControl fade{global,modulationProcessor.parameters};
    PluginTabs tabs;
    juce::Label modeLabel{"","Playback Mode"}, channelLabel{"","Output MIDI Channel"};
    juce::ComboBox mode;
    juce::Slider channel;
    juce::ToggleButton run{"Run"}, passCC{"Pass MIDI CC"}, sync{"Tempo Sync"};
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
