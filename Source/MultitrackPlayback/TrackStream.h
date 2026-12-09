// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Seth Jeffery

#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>

// One audio consumer; this object's worker alone opens, reads and closes files.
class TrackStream final : private juce::Thread {
public:
    static constexpr int openingFrames = 131072;
    static constexpr int pageFrames = 32768;
    static constexpr int pageCount = 4;

    TrackStream(const juce::File&, std::unique_ptr<juce::AudioFormatReader>);
    ~TrackStream() override;
    bool readFrame(juce::int64 frame, float fraction, float* stereo) noexcept;
    void setDemand(juce::int64 frame, juce::int64 loopHead = -1) noexcept {
        headDemand.store(loopHead);
        demand.store(frame);
    }
    double getSampleRate() const noexcept { return rate; }
    juce::int64 getLength() const noexcept { return length; }
    size_t getBufferBytes() const noexcept;
    bool hasReadError() const noexcept { return readError.load(); }
    bool isReaderOpen() const noexcept { return readerOpen.load(); }

#if defined(MULTITRACK_PLAYBACK_TESTING)
    void pauseWorker(bool pause) { paused.store(pause); }
#endif

private:
    struct Page {
        juce::AudioBuffer<float> audio {2, pageFrames + 1};
        std::atomic<juce::int64> number {-1};
    };
    juce::File file;
    const double rate;
    const juce::int64 length;
    juce::AudioBuffer<float> opening;
    std::array<Page, pageCount> pages;
    std::atomic<juce::int64> demand {-1}, headDemand {-1};
    std::atomic<int> hazard {-1};
    std::atomic<bool> readError {false}, readerOpen {true};
#if defined(MULTITRACK_PLAYBACK_TESTING)
    std::atomic<bool> paused {false};
#endif
    std::unique_ptr<juce::AudioFormatReader> reader;
    juce::AudioFormatManager formats;

    bool decode(juce::AudioBuffer<float>&, juce::int64 start, int count);
    bool fillPage(juce::int64 number, const std::array<juce::int64, pageCount>& wanted);
    void run() override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TrackStream)
};
