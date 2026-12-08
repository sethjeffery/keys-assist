// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <JuceHeader.h>

namespace keys_assist {
inline juce::Optional<juce::AudioPlayHead::PositionInfo> hostPosition(const juce::AudioProcessor& processor)
{
    if (const auto* playhead = processor.getPlayHead())
        return playhead->getPosition();
    return {};
}

inline void sendParameterGesture(juce::AudioProcessorParameter& parameter, float normalizedValue)
{
    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost(normalizedValue);
    parameter.endChangeGesture();
}
}
