// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <JuceHeader.h>
#include "../GenerativePad/GenerativeEngine.h"

namespace keys_assist {
class ModulationParameters
{
public:
    static juce::String id(int slot, int control)
    {
        const char* names[] = {"enabled","cc","valueMin","valueMax","waitMin","waitMax","glideMin","glideMax"};
        return "lfo" + juce::String(slot + 1) + "_" + names[control];
    }

    static void addTo(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
    {
        constexpr int defaultCCs[] = {1, 11, 2, 3};
        for (int slot = 0; slot < 4; ++slot) {
            const auto prefix = "Modulator " + juce::String(slot + 1) + " ";
            auto parameterID = [slot](int control) { return juce::ParameterID{id(slot, control), 2}; };
            layout.add(std::make_unique<juce::AudioParameterBool>(parameterID(0), prefix + "Enabled", false));
            layout.add(std::make_unique<juce::AudioParameterInt>(parameterID(1), prefix + "CC", 0, 119, defaultCCs[slot]));
            const char* controls[] = {"Value Min","Value Max","Wait Min","Wait Max","Glide Min","Glide Max"};
            const int initial[] = {23,127,25,45,15,35};
            for (int i = 0; i < 6; ++i)
                layout.add(std::make_unique<juce::AudioParameterInt>(parameterID(i + 2),
                    prefix + controls[i], 0, i < 2 ? 127 : 100, initial[i]));
        }
    }

    explicit ModulationParameters(juce::AudioProcessorValueTreeState& state)
    {
        for (size_t slot = 0; slot < parameters.size(); ++slot)
            for (size_t control = 0; control < parameters[slot].size(); ++control)
                parameters[slot][control] = state.getRawParameterValue(id((int) slot, (int) control));
    }

    void readInto(generative::Settings& settings) const
    {
        std::array<bool, 120> assigned{};
        for (size_t i = 0; i < settings.lfos.size(); ++i) {
            const auto& slot = parameters[i];
            auto read = [&](size_t control) { return slot[control]->load(std::memory_order_relaxed); };
            const auto cc = (size_t) read(1);
            const bool enabled = read(0) > .5f && !assigned[cc];
            assigned[cc] |= enabled;
            const auto value = std::minmax({read(2), read(3)});
            const auto wait = std::minmax({read(4) * .01f, read(5) * .01f});
            const auto glide = std::minmax({read(6) * .01f, read(7) * .01f});
            settings.lfos[i] = {enabled, (int) cc, (int) value.first, (int) value.second,
                                wait.first, wait.second, glide.first, glide.second};
        }
    }

    std::array<std::atomic<int>, 4> current{{-1, -1, -1, -1}};
    void updateReadouts(const generative::GenerativeEngine& engine)
    {
        for (size_t i = 0; i < current.size(); ++i)
            current[i].store(engine.lfoValue(i), std::memory_order_relaxed);
    }

private:
    std::array<std::array<std::atomic<float>*, 8>, 4> parameters{};
};
}
