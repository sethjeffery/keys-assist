// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Seth Jeffery

#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
class PadButton final : public juce::TextButton {
public:
    explicit PadButton(const juce::String& name) : TextButton(name) {
        setTooltip(name + " pad. Background fill shows the current audio level.");
    }
    void setPlaybackLevel(float value, bool isSelected, bool hasAssignment) {
        level = juce::jlimit(0.0f, 1.0f, value); selected = isSelected; assigned = hasAssignment; repaint();
    }
    bool hasAssignment() const { return assigned; }
    bool isSelected() const { return selected; }
    float getPlaybackLevel() const { return level; }
    void paintButton(juce::Graphics&, bool, bool) override;
private:
    float level = 0;
    bool selected = false, assigned = false;
};

class FileButton final : public juce::TextButton {
public:
    FileButton() : TextButton("Assign audio") {}
    void paintButton(juce::Graphics&, bool, bool) override;
};

class PlaybackButton final : public juce::TextButton {
public:
    PlaybackButton() : TextButton("Start playback") { setClickingTogglesState(true); }
    void paintButton(juce::Graphics&, bool, bool) override;
};

class PadPlayerEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PadPlayerEditor(PadPlayerProcessor&);
    void resized() override;
    void paint(juce::Graphics&) override;
private:
    void timerCallback() override;
    PadPlayerProcessor& padProcessor;
    std::array<std::unique_ptr<PadButton>,12> keys;
    FileButton choose;
    PlaybackButton play;
    juce::ToggleButton midiTrigger {"Trigger via MIDI note"};
    juce::ComboBox playbackMode;
    juce::Label playbackModeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiTriggerAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> playbackModeAttach;
    juce::Slider crossfade, fade, volume;
    juce::Label crossfadeLabel, fadeLabel, volumeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> crossfadeAttach, fadeAttach, volumeAttach;
    std::unique_ptr<juce::FileChooser> chooser;
    int selectedKey = 0;
};
