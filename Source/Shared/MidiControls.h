// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "EditorComponents.h"

namespace keys_assist {
inline constexpr int midiCCCount = 120;
using UsedControllers = std::array<bool, midiCCCount>;

juce::String controllerLabel(int number);
void showControllerPicker(juce::Component& target, const UsedControllers& used, int selected,
                          std::function<void(int)> choose);

inline std::unique_ptr<juce::AudioParameterFloat> fadeInParameter(int version)
{
    return std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"fadeIn", version},
        "Fade In", juce::NormalisableRange<float>{0.f, 60.f, .1f}, 0.f,
        juce::AudioParameterFloatAttributes{}.withLabel("s"));
}

class FadeInControl final
{
public:
    FadeInControl(GlobalPanel& panel, juce::AudioProcessorValueTreeState& state)
        : attachment(state, "fadeIn", slider)
    {
        label.setText("Fade In", juce::dontSendNotification);
        slider.setTitle("Fade In");
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 82, 24);
        slider.setTooltip("Fade in via MIDI expression (CC11) when playback starts.");
        slider.textFromValueFunction = [](double value) {
            return value <= 0 ? juce::String("Off") : juce::String(value, 1) + " s";
        };
        slider.updateText();
        panel.addAndMakeVisible(label);
        panel.addAndMakeVisible(slider);
    }

    void layout(int x, int y) { GlobalPanel::field(label, slider, x, y); }

private:
    juce::Label label;
    juce::Slider slider;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};
}
