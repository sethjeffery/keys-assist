// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "../Shared/ModulationPanel.h"
#include "GenerativePadProcessor.h"
class GenerativePadEditor : public juce::AudioProcessorEditor,private juce::Timer {
public:
    explicit GenerativePadEditor(GenerativePadProcessor&);
    ~GenerativePadEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    GenerativePadProcessor& padProcessor;
    struct FlatLook : PluginTabLook {
        void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool) override;
        void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
    } look;
    using RangeDial = keys_assist::RangeDial;
    struct LockButton : juce::Button {
        LockButton() : Button("Lock note") {}
        void paintButton(juce::Graphics&,bool,bool) override;
    };
    PlaybackButton play;
    HelpButton help;
    juce::Component playbackPanel;
    keys_assist::ModulationPanel lfoPanel{padProcessor.parameters,padProcessor.modulation};
    GlobalPanel globalPanel;
    keys_assist::FadeInControl fadeIn{globalPanel,padProcessor.parameters};
    HelpPage performancePage, modulationPage, globalPage;
    PluginTabs tabs;
    std::array<juce::Label,6> labels;
    std::array<juce::ComboBox,3> choices;
    std::array<juce::Label,2> tonicLabels;
    juce::Label rootLabel;
    juce::ComboBox presets;
    juce::ToggleButton tempoSync{"Sync"}, chordMovement{"Chord Movement"};
    bool syncDisplayed=false;
    std::array<juce::TextButton,12> rootKeys;
    juce::TextButton copyRootMap;
    juce::TooltipWindow tooltips{this};
    juce::Slider midiChannel;
    RangeDial jumpBias, velocity;
    juce::Label jumpBiasLabel, velocityLabel;
    std::array<RangeDial,3> playbackRanges;
    std::array<juce::ToggleButton,5> toggles;
    struct Keyboard : juce::Component {
        explicit Keyboard(const GenerativePadEditor& owner) : editor(owner) {}
        static constexpr int lockHeight=19, keyY=35, particleHeight=30;
        static constexpr double particleLifetime=950.0;
        struct Emitter {
            struct Particle { double birth=0; float offset=0; };
            std::array<Particle,6> particles{};
            size_t next=0;
            double lastBirth=0;
            bool update(double now,int noteVelocity);
        };
        std::array<Emitter,generative::pitchCount> emitters;
        bool particlesVisible=false;
        void paintOverChildren(juce::Graphics&) override;
    private:
        const GenerativePadEditor& editor;
    } keyboard{*this};
    juce::Viewport keyboardViewport;
    std::array<juce::TextButton,generative::pitchCount> keys;
    std::array<LockButton,generative::pitchCount> locks;
    using State=juce::AudioProcessorValueTreeState;
    std::vector<std::unique_ptr<State::ComboBoxAttachment>> choiceAttachments;
    std::vector<std::unique_ptr<State::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<State::ButtonAttachment>> buttonAttachments;
    void timerCallback() override;
};
