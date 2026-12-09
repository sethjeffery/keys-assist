// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "../Shared/HostControls.h"
#include "../Shared/ModulationParameters.h"

class GenerativeModulationProcessor final : public juce::AudioProcessor {
public:
    GenerativeModulationProcessor();
    void prepareToPlay(double,int) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Generative Modulation"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return getName(); }
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;

    juce::AudioProcessorValueTreeState parameters;
    keys_assist::ModulationParameters modulation{parameters};
    std::atomic<bool> running{false};

private:
    enum Parameter { channel, mode, run, sync, passCC, fadeIn, parameterCount };
    static constexpr const char* ids[] = {"channel","mode","run","sync","ccPassThrough","fadeIn"};
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();
    void process(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool bypassed);
    std::array<std::atomic<float>*,parameterCount> values{};
    keys_assist::PlaybackClock playback;
    generative::GenerativeEngine engine;
    juce::MidiBuffer incoming;
    std::atomic<bool> resetRequested{false};
};
