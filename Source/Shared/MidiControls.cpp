// SPDX-License-Identifier: AGPL-3.0-only
#include "MidiControls.h"

namespace keys_assist {
juce::String controllerLabel(int number)
{
    auto label = "CC " + juce::String(number);
    const auto* name = juce::MidiMessage::getControllerName(number);
    if (name == nullptr) return label;
    auto shortName = juce::String(name).upToFirstOccurrenceOf(" (", false, false);
    if (number == 1) shortName = "Mod Wheel";
    if (number == 10 || number == 42) shortName = "Pan";
    if (number == 64) shortName = "Sustain";
    if (number == 66) shortName = "Sostenuto";
    if (number == 98 || number == 99) shortName = "NRPN";
    if (number == 100 || number == 101) shortName = "RPN";
    if ((number >= 32 && number < 64) || number == 98 || number == 100)
        shortName += " LSB";
    return label + " - " + shortName;
}

namespace {
class ControllerPicker final : private juce::ListBoxModel, public juce::ListBox
{
public:
    ControllerPicker(UsedControllers unavailable, int current, std::function<void(int)> choose)
        : juce::ListBox("MIDI CC picker"), used(unavailable), selected(current), onChoose(std::move(choose))
    {
        setModel(this);
        setMouseMoveSelectsRows(true);
        setRowHeight(25);
        setSize(252,250);
        setColour(backgroundColourId,tabContentColour);
        if (selected >= 0) selectRow(selected);
    }

    ~ControllerPicker() override { setModel(nullptr); }

private:
    int getNumRows() override { return midiCCCount; }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool highlighted) override
    {
        if (highlighted) g.fillAll(juce::Colour(0xff354d57));
        g.setColour(juce::Colours::white.withAlpha(used[(size_t)row] ? .4f : 1.f));
        g.setFont(juce::FontOptions(13.f));
        g.drawFittedText(controllerLabel(row), 18, 0, width-24, height, juce::Justification::centredLeft, 1);
        if (row == selected) {
            g.setColour(juce::Colour(0xff59d1bf));
            g.fillEllipse(6.f, height*.5f-2.5f, 5.f, 5.f);
        }
    }

    juce::String getNameForRow(int row) override { return controllerLabel(row); }
    void listBoxItemClicked(int row, const juce::MouseEvent&) override { returnKeyPressed(row); }
    void returnKeyPressed(int row) override
    {
        if (!juce::isPositiveAndBelow(row,midiCCCount) || used[(size_t)row] || !onChoose) return;
        if (auto* callout = findParentComponentOfClass<juce::CallOutBox>()) callout->dismiss();
        auto choose = std::move(onChoose);
        choose(row);
    }

    const UsedControllers used;
    const int selected;
    std::function<void(int)> onChoose;
};
}

void showControllerPicker(juce::Component& target, const UsedControllers& used, int selected,
                          std::function<void(int)> choose)
{
    auto picker = std::make_unique<ControllerPicker>(used,selected,std::move(choose));
    auto* list = picker.get();
    auto* parent = target.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (parent == nullptr) return;
    // Keep the picker on the editor peer so hover uses delivered mouse events in embedded hosts.
    auto& callout = juce::CallOutBox::launchAsynchronously(
        std::move(picker), parent->getLocalArea(&target,target.getLocalBounds()), parent);
    callout.setDismissalMouseClicksAreAlwaysConsumed(true);
    list->grabKeyboardFocus();
}
}
