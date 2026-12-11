// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "GenerativeModulationProcessor.h"
#include "../Shared/ModulationPanel.h"

class ModulatorPanel final : public juce::Component, private juce::ListBoxModel {
public:
    explicit ModulatorPanel(GenerativeModulationProcessor&);
    void resized() override;
    void update();

private:
    using Modulator=modulator::Modulator;
    void select(int cc);
    void edit(const std::function<void(Modulator&)>&);
    void showControllers();
    bool available(int cc) const;

    int getNumRows() override { return (int)controllers.size(); }
    void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
    void selectedRowsChanged(int) override;

    struct Graph final : juce::Component {
        explicit Graph(ModulatorPanel& p) : panel(p) { setWantsKeyboardFocus(true); }
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        bool keyPressed(const juce::KeyPress&) override;
        juce::Rectangle<float> plot() const {
            auto bounds=getLocalBounds().toFloat().reduced(30.f,18.f);
            return panel.shown.type==modulator::Type::envelope ? bounds.withTrimmedTop(22.f) : bounds;
        }
        ModulatorPanel& panel;
        float valueY(double) const;
        juce::Point<float> rangePosition() const;
        juce::Point<float> rangeGrabOffset,lastRangePointer;
        int snappedValue(float y,std::initializer_list<int>) const;
        int snappedTick(float x) const;
        enum class Handle { none, base, range };
        Handle handle=Handle::none;
        int node=-1;
        float playPosition=-1.f;
    };

    GenerativeModulationProcessor& processor;
    uint64_t revision=~uint64_t{0};
    int selected=-1, beatsPerBar=4;
    bool refreshing=false;
    std::vector<int> controllers;
    Modulator shown;
    juce::ListBox list{"Modulators",this};
    juce::TextButton add{"+"}, remove{"Remove"}, ccButton;
    std::array<juce::TextButton,3> typeButtons;
    struct WaveButton final : juce::TextButton {
        modulator::Wave waveform=modulator::Wave::sine;
        void paintButton(juce::Graphics&,bool,bool) override;
    };
    std::array<WaveButton,std::size(modulator::waveNames)> waveButtons;
    juce::ComboBox length,trigger;
    juce::ToggleButton loop{"Loop"}, lfoSync{"Sync"}, randomSync{"Sync"};
    juce::Label empty{"","Add a modulator"};
    juce::Label waveLabel{"","Waveform"}, periodLabel{"","Length"};
    juce::Label envLengthLabel{"","Length"}, triggerLabel{"","Trigger"};
    std::array<juce::Label,3> randomLabels;
    std::array<keys_assist::RangeDial,3> randomRanges;
    keys_assist::ModulationReadout readout;
    juce::Slider period;
    Graph graph{*this};
};
