// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Seth Jeffery

#include "PluginEditor.h"
namespace {
const juce::Colour background {0xff141d22}, surface {0xff202d34}, accent {0xff43c6b1};
}

void PadButton::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    const auto bounds = getLocalBounds().toFloat().reduced(1);
    const bool prominent = assigned || selected || level > 0.001f;
    g.setColour((prominent ? surface : juce::Colour(0xff192329)).brighter(highlighted ? 0.08f : 0.0f));
    g.fillRoundedRectangle(bounds, 7);
    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle(bounds, 7);
    g.reduceClipRegion(clip);
    g.setColour(down ? accent.darker(0.2f) : juce::Colour(0xff138f80));
    const float displayLevel = juce::jlimit(0.0f, 1.0f,
        (juce::Decibels::gainToDecibels(level, -60.0f) + 60.0f) / 60.0f);
    g.fillRect(bounds.withTrimmedTop(bounds.getHeight() * (1 - displayLevel)));
    g.restoreState();
    const bool outlined = selected || hasKeyboardFocus(true);
    g.setColour(outlined ? juce::Colour(0xffedf5f6) : juce::Colour(0xff5d7580).withAlpha(prominent ? 0.85f : 0.35f));
    g.drawRoundedRectangle(bounds, 7, outlined ? 1.8f : prominent ? 1.0f : 0.6f);
    g.setColour(prominent || highlighted ? juce::Colour(0xffedf5f6) : juce::Colour(0xff899ba3));
    g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred);
}

void FileButton::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    const auto bounds = getLocalBounds().toFloat().reduced(1);
    g.setColour(surface.brighter(down ? 0.02f : highlighted ? 0.08f : 0.0f));
    g.fillRoundedRectangle(bounds, 8);
    g.setColour(hasKeyboardFocus(true) ? accent : juce::Colour(0xff354952));
    g.drawRoundedRectangle(bounds, 8, 1);
    const float y = bounds.getCentreY();
    g.setColour(accent.withAlpha(isEnabled() ? 1.0f : 0.5f));
    g.drawRoundedRectangle(20, y - 9, 14, 18, 2, 1.3f);
    g.drawLine(24, y - 3, 30, y - 3, 1.2f);
    g.drawLine(24, y + 2, 30, y + 2, 1.2f);
    g.setColour(juce::Colour(0xffe1ecef).withAlpha(isEnabled() ? 1.0f : 0.5f));
    g.setFont(juce::FontOptions(14.0f));
    g.drawText(getButtonText(), getLocalBounds().withTrimmedLeft(50).withTrimmedRight(20), juce::Justification::centredLeft, true);
}

void PlaybackButton::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    const auto bounds = getLocalBounds().toFloat().reduced(1);
    const bool on = getToggleState();
    g.setColour((on ? accent : surface).brighter(highlighted && !down ? 0.08f : 0.0f));
    g.fillRoundedRectangle(bounds, 8);
    g.setColour(hasKeyboardFocus(true) ? juce::Colours::white : on ? accent : juce::Colour(0xff354952));
    g.drawRoundedRectangle(bounds, 8, 1);
    g.setColour(on ? background : juce::Colour(0xffe1ecef));
    const auto centre = bounds.getCentre();
    if (on) g.fillRoundedRectangle(centre.x - 7, centre.y - 7, 14, 14, 2);
    else {
        juce::Path triangle;
        triangle.addTriangle(centre.x - 5, centre.y - 9, centre.x - 5, centre.y + 9, centre.x + 9, centre.y);
        g.fillPath(triangle);
    }
}
static const char* names[]={"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
PadPlayerEditor::PadPlayerEditor(PadPlayerProcessor& p):AudioProcessorEditor(p),padProcessor(p) {
    for(int i=0;i<12;++i) {
        keys[(size_t)i]=std::make_unique<PadButton>(names[i]);
        keys[(size_t)i]->setComponentID(PadPlayerProcessor::getPadParameterID(i));
        addAndMakeVisible(*keys[(size_t)i]);
        keys[(size_t)i]->onClick=[this,i]{ selectedKey=i; padProcessor.requestKey(i); timerCallback(); };
    }
    choose.setComponentID("assignAudio");
    play.setComponentID("playStop");
    play.setTitle("Playback");
    midiTrigger.setComponentID("midiTrigger");
    midiTrigger.setTooltip("Select pads with MIDI notes from any octave. Note-offs leave the pad selected.");
    playbackMode.setComponentID("playbackMode");
    playbackMode.addItemList({"Manual", "Transport"}, 1);
    playbackModeLabel.setText("Playback", juce::dontSendNotification);
    playbackModeLabel.setColour(juce::Label::textColourId, juce::Colour(0xffa8bdc6));
    addAndMakeVisible(midiTrigger);
    addAndMakeVisible(playbackMode);
    addAndMakeVisible(playbackModeLabel);
    midiTriggerAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.parameters, "midiTrigger", midiTrigger);
    playbackModeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.parameters, "playbackMode", playbackMode);
    playbackMode.onChange = [this] { timerCallback(); };
    addAndMakeVisible(choose);addAndMakeVisible(play);
    addAndMakeVisible(crossfade);addAndMakeVisible(fade);addAndMakeVisible(volume);
    addAndMakeVisible(crossfadeLabel);addAndMakeVisible(fadeLabel);addAndMakeVisible(volumeLabel);
    crossfadeLabel.setText("Crossfade",juce::dontSendNotification);
    fadeLabel.setText("Fade",juce::dontSendNotification);
    volumeLabel.setText("Volume",juce::dontSendNotification);
    for (auto* slider : {&crossfade, &fade, &volume}) {
        slider->setSliderStyle(juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 76, 26);
        slider->setColour(juce::Slider::thumbColourId, accent);
        slider->setColour(juce::Slider::trackColourId, accent.darker(0.35f));
        slider->setColour(juce::Slider::backgroundColourId, juce::Colour(0xff2b3b43));
        slider->setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffd5e3e8));
        slider->setColour(juce::Slider::textBoxBackgroundColourId, surface);
        slider->setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }
    for (auto* label : {&crossfadeLabel, &fadeLabel, &volumeLabel}) {
        label->setFont(juce::FontOptions(13.0f));
        label->setColour(juce::Label::textColourId, juce::Colour(0xffa8bdc6));
    }
    crossfade.setTextValueSuffix(" s");
    fade.setTextValueSuffix(" s");
    crossfadeAttach=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.parameters,"crossfade",crossfade);
    fadeAttach=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.parameters,"fade",fade);
    volumeAttach=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.parameters,"volume",volume);
    choose.onClick=[this]{
        chooser=std::make_unique<juce::FileChooser>("Choose pad audio",juce::File{},"*.mp3;*.wav;*.aiff;*.aif;*.flac");
        const int keyToAssign = selectedKey;
        auto safe = juce::Component::SafePointer<PadPlayerEditor>(this);
        choose.setEnabled(false);
        chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe,keyToAssign](const juce::FileChooser& c){
            if (!safe) return;
            auto f=c.getResult();
            if(f.existsAsFile()) safe->padProcessor.loadFile(keyToAssign,f);
            safe->choose.setEnabled(true);
            safe->timerCallback();
        });
    };
    play.onClick=[this]{padProcessor.setPlaying(play.getToggleState());timerCallback();};
    // setSize invokes resized(), so every control must exist first.
    setOpaque(true);
    setSize(800,360);
    startTimerHz(30);timerCallback();
}
void PadPlayerEditor::timerCallback() {
    selectedKey = padProcessor.getSelectedKey();
    const auto filename = padProcessor.getFileName(selectedKey);
    choose.setButtonText(filename.isEmpty() ? "Assign audio" : filename);
    auto tooltip = filename.isEmpty() ? "Choose audio for " + juce::String(names[selectedKey]) : filename + " — click to replace audio";
    const auto status = padProcessor.getLoadStatus(selectedKey);
    if (status.isNotEmpty() && status != "Ready" && status != "Unassigned") tooltip += "\n" + status;
    choose.setTooltip(tooltip);
    const bool manual = !padProcessor.isTransportMode();
    if (play.isVisible() != manual) { play.setVisible(manual); resized(); repaint(); }
    const bool running = padProcessor.isPlaying();
    play.setToggleState(running, juce::dontSendNotification);
    play.setButtonText(running ? "Stop playback" : "Start playback");
    play.setTooltip(running ? "Fade out and stop" : "Fade in and play");
    for (int i = 0; i < 12; ++i)
        keys[(size_t) i]->setPlaybackLevel(padProcessor.getPadLevel(i), i == selectedKey,
                                         padProcessor.getFileName(i).isNotEmpty());
}
void PadPlayerEditor::paint(juce::Graphics& g) {
    g.fillAll(background);
    g.setColour(juce::Colour(0xff2b3b43));
    const float y = (float) choose.getBottom() + 18;
    g.drawLine(24, y, (float) getWidth() - 24, y, 1);
}
void PadPlayerEditor::resized() {
    auto r = getLocalBounds().reduced(24);
    const auto top = r.removeFromTop(60);
    for (int i = 0; i < 12; ++i) {
        const int left = top.getX() + i * top.getWidth() / 12;
        const int right = top.getX() + (i + 1) * top.getWidth() / 12;
        keys[(size_t) i]->setBounds(juce::Rectangle<int>(left, top.getY(), right - left, top.getHeight()).reduced(3, 0));
    }
    r.removeFromTop(18);
    auto buttons = r.removeFromTop(60);
    if (play.isVisible()) {
        play.setBounds(buttons.removeFromRight(64));
        buttons.removeFromRight(12);
    }
    choose.setBounds(buttons);
    r.removeFromTop(26);
    auto options = r.removeFromTop(36);
    playbackModeLabel.setBounds(options.removeFromLeft(94));
    playbackMode.setBounds(options.removeFromLeft(140).reduced(0, 4));
    options.removeFromLeft(24);
    midiTrigger.setBounds(options);
    const int sliderHeight = juce::jmin(36, r.getHeight() / 3);
    for (auto pair : {std::pair<juce::Label*, juce::Slider*>{&crossfadeLabel, &crossfade}, {&fadeLabel, &fade}, {&volumeLabel, &volume}}) {
        auto line = r.removeFromTop(sliderHeight);
        pair.first->setBounds(line.removeFromLeft(94));
        pair.second->setBounds(line);
    }
}
