// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <JuceHeader.h>
#include "Engine.h"
class ArrangerProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    ArrangerProcessor();
    ~ArrangerProcessor() override { stopTimer(); }
    std::atomic<int> learnSlot{-1};
    void applyMidiLearn();
    void cancelMidiLearn() { learnSlot.store(-1);learnedTrigger.store(-1); }
    arranger::Song song() const;
    void update(arranger::Song);
    void request(int slot) { requested.store(slot); }
    std::atomic<int> playing{0},queued{-1},requested{-1};
    std::atomic<double> position{0},bpm{120};
    std::atomic<int> numerator{4},denominator{4};
    std::atomic<bool> running{false},hostMeter{false};
    void prepareToPlay(double,int) override;
    void releaseResources() override { reset.store(true); }
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Arranger"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Arranger"; }
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
private:
    // Three fixed snapshots; the audio thread protects its slot, producers never write it.
    std::array<arranger::Song,3> snapshots{};
    std::atomic<int> published{0},reader{-1};
    mutable juce::CriticalSection producerLock;
    arranger::Engine engine;
    juce::MidiBuffer input;
    std::array<std::array<bool,128>,16> forwarded{};
    std::array<std::array<uint16_t,128>,16> consumed{};
    double rate=44100,manualBeat=0,expectedBeat=0;
    int ccClock=0,lastTranspose=0,lastChannel=1;
    std::atomic<int> learnedTrigger{-1};
    void timerCallback() override { applyMidiLearn(); }
    std::atomic<bool> reset{false};
    void process(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool);
};
