// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Seth Jeffery

#pragma once
#include <JuceHeader.h>
#include "TrackStream.h"
#include <array>
#include <atomic>

class MultitrackPlaybackProcessor : public juce::AudioProcessor, private juce::Thread, private juce::Timer,
                           private juce::AudioProcessorValueTreeState::Listener {
public:
    MultitrackPlaybackProcessor();
    ~MultitrackPlaybackProcessor() override;
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Multitrack Playback"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // Call these from the message thread, never from processBlock.
    bool loadFile(int key, const juce::File& file);
    void requestKey(int key);
    void setPlaying(bool shouldPlay);
    int getSelectedKey() const { return selectedPad.load(); }
    static const char* getPadParameterID(int key);
    bool isTransportMode() const { return parameters.getRawParameterValue("playbackMode")->load() >= 0.5f; }
    bool isPlaying() const { return playback.load() != Playback::stopped; }
    juce::String getFileName(int key) const;
    juce::String getLoadStatus(int key) const;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    float getPadLevel(int key) const { return key >= 0 && key < 12 ? padLevels[(size_t) key].load() : 0; }
    uint64_t getUnderrunCount() const { return underruns.load(); }
#if defined(MULTITRACK_PLAYBACK_TESTING)
    void syncControllerParametersForTesting() { syncControllerParameters(); }
    float getPadGainForTesting(int key) const {
        return audioBank ? voices[(size_t) key].gain * masterGain * voices[(size_t) key].streamGain : 0;
    }
    void pauseStreamsForTesting(bool pause) {
        if (audioBank) for (auto& stream : audioBank->samples) if (stream) stream->pauseWorker(pause);
    }
    size_t getStreamBufferBytesForTesting() const {
        size_t bytes = 0;
        if (audioBank) for (const auto& stream : audioBank->samples) if (stream) bytes += stream->getBufferBytes();
        return bytes;
    }
#endif
    juce::AudioProcessorValueTreeState parameters;

private:
    struct Bank { std::array<std::shared_ptr<TrackStream>, 12> samples; };
    juce::AudioFormatManager formats;
    mutable juce::CriticalSection fileLock;
    std::array<juce::File, 12> files;
    std::array<juce::String, 12> statuses;
    std::array<bool, 12> dirty {};
    std::atomic<Bank*> published { nullptr }, hazard { nullptr }, candidateHazard { nullptr };
    std::unique_ptr<Bank> bank;
    std::vector<std::unique_ptr<Bank>> retired;
    Bank* audioBank = nullptr;
    struct Voice {
        // Source frame position scaled by the host sample rate.
        double phase = 0, overlap = 0;
        float gain = 0, transitionGain = 0, streamGain = 1;
        std::array<float, 2> lastFrame {};
        bool buffering = false;
    };
    std::array<Voice, 12> voices {};
    std::array<std::atomic<float>, 12> padLevels {};
    std::atomic<uint64_t> underruns {0};
    std::atomic<int> pendingKey { 0 }, selectedPad { 0 };
    enum class Playback { stopped, starting, running };
    std::atomic<Playback> playback { Playback::stopped };
    std::atomic<juce::Thread::ThreadID> feedbackThread { nullptr };
    double sampleRateHz = 44100.0;
    int activeKey = -1, desiredKey = -1;
    int transitionSamples = 1, transitionPosition = 0;
    float masterGain = 0.0f, masterPosition = 0.0f, smoothedVolume = 0.8f;
    void run() override;
    void parameterChanged(const juce::String&, float) override;
    void timerCallback() override { syncControllerParameters(); }
    void syncControllerParameters();
    void acquireBank();
    void rewindVoice(int key);
    void beginTransition(int key);
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MultitrackPlaybackProcessor)
};
