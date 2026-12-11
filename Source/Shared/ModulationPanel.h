// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "MidiControls.h"
#include "ModulationParameters.h"

namespace keys_assist {
struct RangeDial : juce::Component, juce::SettableTooltipClient, private juce::Value::Listener {
    RangeDial();
    juce::Slider base, variation;
    juce::String unit;
    bool expandLowValues=false;
    std::function<juce::String(double)> format;
    void setVariationEnabled(bool);
    void setSyncSteps(int);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    bool keyPressed(const juce::KeyPress&) override;

private:
    bool variationEnabled=true, variationOnUpperSide=true;
    int syncSteps=0;
    juce::Slider* dragged=nullptr;
    std::unique_ptr<juce::Slider::ScopedDragNotification> gesture;
    float previousAngle=0, dragAngle=0;
    void valueChanged(juce::Value&) override { repaint(); }
    bool canVary() const { return variationEnabled && syncSteps==0; }
    juce::Point<float> centre() const;
    float angleAt(juce::Point<float>) const;
    float position(double);
    float variationHandleAngle(double value,double low,double high);
    double valueAtAngle(float);
    double snappedBase(double);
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
