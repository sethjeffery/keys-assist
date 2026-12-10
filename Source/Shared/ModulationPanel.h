// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "MidiControls.h"
#include "ModulationParameters.h"

namespace keys_assist {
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

void formatRandomRanges(std::array<RangeDial,3>&, bool synced);

class ModulationReadout final : public juce::Slider {
public:
    ModulationReadout();
    ~ModulationReadout() override { setLookAndFeel(nullptr); }
    void update(int value);

private:
    struct ReadoutLook : juce::LookAndFeel_V4 {
        juce::Label* createSliderTextBox(juce::Slider&) override;
        void drawLinearSlider(juce::Graphics&,int,int,int,int,float,float,float,
                              juce::Slider::SliderStyle,juce::Slider&) override;
    } look;
    int displayed=-2;
};

class ModulationPanel final : public juce::Component {
public:
    ModulationPanel(juce::AudioProcessorValueTreeState&, const ModulationParameters&);
    void resized() override;
    void update(bool synced);

private:
    const std::array<std::atomic<int>,4>& readouts;
    bool syncDisplayed=false;
    std::array<juce::ToggleButton,4> lfoEnabled;
    std::array<ModulationReadout,4> lfoReadout;
    std::array<juce::Label,5> lfoLabels;
    std::array<juce::TextButton,4> lfoCC;
    std::array<std::array<RangeDial,3>,4> lfoRanges;
    using State=juce::AudioProcessorValueTreeState;
    std::array<std::unique_ptr<juce::ParameterAttachment>,4> ccAttachments;
    std::vector<std::unique_ptr<State::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<State::ButtonAttachment>> buttonAttachments;
};
}
