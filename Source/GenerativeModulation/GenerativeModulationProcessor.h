// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "../Shared/HostControls.h"
#include "ModulatorBank.h"

class GenerativeModulationProcessor final : public juce::AudioProcessor {
public:
    GenerativeModulationProcessor();
    void prepareToPlay(double,int) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Modulator"; }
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
    modulator::Bank modulators() const;
    void setModulator(int cc,const modulator::Modulator&);
    bool moveModulator(int from,int to);
    uint64_t modulatorRevision() const { return revision.load(); }
    float currentPosition(int cc) const {
        return running.load(std::memory_order_relaxed) ? positions[(size_t)cc].load(std::memory_order_relaxed) : -1.f;
    }
    int currentValue(int cc) const {
        return running.load(std::memory_order_relaxed) ? readouts[(size_t)cc].load(std::memory_order_relaxed) : -1;
    }
    std::atomic<bool> running{false};
    std::atomic<int> beatsPerBar{4};

private:
    enum Parameter { channel, mode, run, sync, passCC, fadeIn, parameterCount };
    static constexpr const char* ids[] = {"channel","mode","run","sync","ccPassThrough","fadeIn"};
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();
    void process(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool bypassed);
    std::array<std::atomic<float>*,parameterCount> values{};
    keys_assist::PlaybackClock playback;
    void publishModulators(const modulator::Bank&);
    std::unique_ptr<std::array<modulator::Bank,3>> banks=std::make_unique<std::array<modulator::Bank,3>>();
    mutable juce::CriticalSection bankLock;
    std::atomic<int> published{0},reader{-1};
    std::atomic<uint64_t> revision{0};
    std::array<std::atomic<int>,modulator::controllerCount> readouts{};
    std::array<std::atomic<float>,modulator::controllerCount> positions{};
    struct Voice {
        modulator::Type type=modulator::Type::absent;
        modulator::Trigger trigger=modulator::Trigger::start;
        bool triggered=false;
        double phase=0;
        int64_t next=0,phaseTime=0;
        int last=-1,rest=0;
        generative::RandomCurve random;
    };
    std::array<Voice,modulator::controllerCount> voices{};
    std::array<std::array<uint16_t,128>,16> heldNotes{};
    int notesHeld=0,activeChannel=1,expressionValue=-1;
    double sampleRate=44100,lastBpm=120;
    bool wasSynced=false,playing=false;
    int64_t clock=0,fadeEnd=-1,nextFadeUpdate=0;
    keys_assist::HeldExpression heldExpression;
    generative::RandomGenerator random;
    juce::MidiBuffer incoming;
    std::atomic<bool> resetRequested{false};
};
