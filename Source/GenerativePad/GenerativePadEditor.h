// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "../Shared/EditorComponents.h"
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
        juce::Label* createSliderTextBox(juce::Slider&) override;
        void drawLinearSlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider::SliderStyle,juce::Slider&) override;
        void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool) override;
        void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
    } look;
    struct RangeDial : juce::Component {
        RangeDial();
        juce::Slider minimum, maximum;
        juce::String unit;
        bool expandLowValues=false, singleValue=false;
        std::function<juce::String(double)> format;
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
    private:
        juce::Slider* dragged=nullptr;
        double valueAt(juce::Point<float>);
    };
    struct LockButton : juce::Button {
        LockButton() : Button("Lock note") {}
        void paintButton(juce::Graphics&,bool,bool) override;
    };
    PlaybackButton play;
    juce::Component playbackPanel,lfoPanel;
    GlobalPanel globalPanel;
    PluginTabs tabs;
    std::array<juce::ToggleButton,4> lfoEnabled;
    std::array<juce::Slider,4> lfoReadout;
    std::array<juce::Label,5> lfoLabels;
    std::array<juce::Label,4> lfoCC;
    std::array<std::unique_ptr<juce::ParameterAttachment>,4> ccAttachments;
    std::array<std::array<RangeDial,3>,4> lfoRanges;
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
    juce::Slider midiChannel, fadeIn;
    RangeDial jumpBias, velocity;
    juce::Label jumpBiasLabel, velocityLabel, fadeInLabel;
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
