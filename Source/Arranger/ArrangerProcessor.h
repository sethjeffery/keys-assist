// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <JuceHeader.h>
#include "Engine.h"
#include "../Shared/ExpressionFade.h"
class ArrangerProcessor : public juce::AudioProcessor, private juce::Timer, private juce::AudioProcessorValueTreeState::Listener {
public:
    ArrangerProcessor();
    ~ArrangerProcessor() override;
    juce::AudioProcessorValueTreeState parameters;
    std::atomic<unsigned> enabledSections{1};
    std::atomic<int> learnSlot{-1};
    void applyMidiLearn();
    void cancelMidiLearn() { learnSlot.store(-1);learnedTrigger.store(-1); }
    arranger::Song song() const;
    int currentSectionIndex() const;
    juce::String sectionName(int slot) const;
    juce::StringArray sectionNames() const;
    void copySong(arranger::Song&,uint64_t* revision=nullptr) const;
    uint64_t revision() const { return stateRevision.load(); }
    void update(const arranger::Song&,bool syncControls=true);
    void auditionNote(int pitch,int velocity);
    void stopAudition() { setAuditionCommand(0); }
    void releaseAuditionNote() { setAuditionCommand(0x8000); }
    void request(int slot) { requested.store(slot); }
    std::atomic<int> playing{0},queued{-1},requested{-1};
    std::atomic<double> position{0},bpm{120};
    std::atomic<int> numerator{4},denominator{4};
    std::atomic<bool> running{false},hostMeter{false};
    void prepareToPlay(double,int) override;
    void releaseResources() override { stopAudition();reset.store(true);running.store(false); }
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
    std::unique_ptr<std::array<arranger::Song,3>> snapshots = std::make_unique<std::array<arranger::Song,3>>();
    std::atomic<int> published{0},reader{-1};
    std::atomic<uint64_t> stateRevision{0};
    mutable juce::CriticalSection producerLock;
    arranger::Engine engine;
    arranger::Song renderSong;
    std::array<std::atomic<float>*,10> controlValues{};
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();
    void readParameters(arranger::Song&) const;
    void writeParameters(const arranger::Song&);
    void parameterChanged(const juce::String&,float) override { stateRevision.fetch_add(1); }
    std::array<juce::AudioProcessorParameter*,16> sectionParameters{};
    std::array<float,16> reportedSections{};
    juce::AudioProcessorParameter* currentSection=nullptr;
    juce::String reportedSectionName;
    float reportedCurrentSection=-1;
    juce::MidiBuffer input;
    std::array<std::array<bool,128>,16> forwarded{};
    std::array<std::array<uint16_t,128>,16> consumed{};
    std::atomic<uint64_t> auditionCommand{0};uint64_t lastAuditionCommand=0;
    int auditionPitch=-1,auditionChannel=1,auditionFrames=0;
    void setAuditionCommand(uint16_t);
    void releaseAudition(juce::MidiBuffer&,int sample,double beat,bool restorePattern);
    double rate=44100,manualBeat=0,expectedBeat=0;
    keys_assist::HeldExpression heldExpression;
    int64_t fadeElapsed=0,fadeDuration=0,fadeNextUpdate=0;
    int fadeLevel=127,lastExpression=-1;
    int ccClock=0,lastTranspose=0,lastChannel=1;
    std::atomic<int> learnedTrigger{-1};
    void timerCallback() override;
    std::atomic<bool> reset{false};
    void process(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool);
};
