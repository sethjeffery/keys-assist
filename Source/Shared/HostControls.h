// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <JuceHeader.h>
#include <limits>

namespace keys_assist {
inline juce::Optional<juce::AudioPlayHead::PositionInfo> hostPosition(const juce::AudioProcessor& processor)
{
    if (const auto* playhead = processor.getPlayHead())
        return playhead->getPosition();
    return {};
}

class PlaybackClock
{
public:
    void prepare(double rate) { sampleRate = rate; reset(); }
    void reset() { expectedSample.reset(); }

    struct Block {
        double bpm = 120, barBeats = 4;
        int beatsPerBar = 4;
        bool available = false, playing = false, discontinuity = false;
    };

    Block read(const juce::AudioProcessor& processor, bool transport, int frames)
    {
        Block block;
        std::optional<int64_t> sample;
        if (const auto position = hostPosition(processor)) {
            block.available = true;
            block.playing = position->getIsPlaying();
            if (const auto tempo = position->getBpm(); tempo && std::isfinite(*tempo) && *tempo > 0)
                block.bpm = *tempo;
            if (const auto meter = position->getTimeSignature(); meter && meter->numerator>0 && meter->denominator>0) {
                block.beatsPerBar = meter->numerator;
                block.barBeats = 4.0 * meter->numerator / meter->denominator;
            }
            if (const auto time = position->getTimeInSamples()) sample = *time;
        }
        if (transport && block.playing && sample && expectedSample) {
            const auto [earlier, later] = std::minmax(*sample, *expectedSample);
            const auto distance = static_cast<uint64_t>(later) - static_cast<uint64_t>(earlier);
            block.discontinuity = static_cast<double>(distance) > std::max(2.0, sampleRate * .1);
        }
        reset();
        if (block.playing && sample && *sample <= std::numeric_limits<int64_t>::max() - frames)
            expectedSample = *sample + frames;
        return block;
    }

    bool canRender(int frames) const { return frames <= sampleRate * 10; }

private:
    double sampleRate = 44100;
    std::optional<int64_t> expectedSample;
};

inline void sendParameterGesture(juce::AudioProcessorParameter& parameter, float normalizedValue)
{
    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost(normalizedValue);
    parameter.endChangeGesture();
}
}
