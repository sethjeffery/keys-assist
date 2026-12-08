// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <JuceHeader.h>
#include "GenerativeEngine.h"
class GenerativePadProcessor : public juce::AudioProcessor, private juce::Timer,
                             private juce::AudioProcessorValueTreeState::Listener {
public:
    enum Parameter { root,movementMin,movementMax,densityMin,densityMax,spaceMin,spaceMax,sync,chordMovement,
                     channel,mode,run,passThrough,ccPassThrough,tonicFromMidi,tonicChannel,tonicOctave,consumeTonic,jumpBias,velocityMin,velocityMax,fadeIn,parameterCount };
    static constexpr const char* ids[]={"root","movementMin","movementMax","densityMin","densityMax","spaceMin","spaceMax","sync","chordMovement",
        "channel","mode","run","passThrough","ccPassThrough","tonicFromMidi","tonicChannel","tonicOctave","consumeTonic","jumpBias","velocityMin","velocityMax","fadeIn"};
    GenerativePadProcessor();
    ~GenerativePadProcessor() override;
    void requestRoot(int key);
    void copyRootMapToAll();
    int selectedRoot() const { return activeRoot.load(); }
    void prepareToPlay(double,int) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Generative Pad"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return (int)std::size(presetNames); }
    int getCurrentProgram() override { return currentProgram.load(); }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    juce::AudioProcessorValueTreeState parameters;
    std::atomic<bool> running{false},hostPositionAvailable{false};
    std::array<std::atomic<int>,4> lfoValues{{-1,-1,-1,-1}};
    static juce::String lfoId(int slot,int control);
    std::array<std::atomic<int>,generative::pitchCount> noteVelocities{};
    static constexpr uint64_t pitchBits=(uint64_t{1}<<generative::pitchCount)-1;
    uint64_t selectedPitches() const;
    void togglePitch(int note);
    uint64_t lockedPitches() const;
    void toggleLock(int note);
private:
    static constexpr const char* keyIds[]={"key_c","key_cs","key_d","key_eb","key_e","key_f",
        "key_fs","key_g","key_ab","key_a","key_bb","key_b"};
    static constexpr const char* keyNames[]={"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
    std::atomic<int> activeRoot{2};
    std::array<juce::RangedAudioParameter*,12> keyParameters{};
    juce::RangedAudioParameter* rootParameter=nullptr;
    void parameterChanged(const juce::String&,float) override;
    void timerCallback() override { syncRootButtons(); }
    void syncRootButtons();
    static constexpr const char* presetNames[]={"Drone","Drone Low","Drone 1+5","Texture","Texture Thick","Melody","Sprinkle",
        "Texture (minor)","Texture Thick (minor)","Melody (minor)","Sprinkle (minor)"};
    std::atomic<int> currentProgram{3};
    struct RootKeyboard {
        std::atomic<uint64_t> selected{0}, locked{0};
    };
    std::array<RootKeyboard,12> keyboards{};
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();
    std::array<std::atomic<float>*,parameterCount> values{};
    std::array<std::array<std::atomic<float>*,8>,4> lfoParameters{};
    generative::GenerativeEngine engine;
    juce::MidiBuffer incoming;
    std::array<std::array<uint16_t,128>,16> consumedTonicNotes{};
    std::atomic<bool> resetRequested{false};
    double sampleRateHz=44100;
    std::optional<int64_t> expectedHostSample;
    generative::Settings settings() const;
    void process(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool bypassed);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GenerativePadProcessor)
};
