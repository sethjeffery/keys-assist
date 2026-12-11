// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <JuceHeader.h>
#include "../GenerativePad/GenerativeEngine.h"

namespace keys_assist {
inline void addVariationParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout,
                                   const juce::String& baseID,const juce::String& amountID,
                                   const juce::String& name,float minimum,float maximum,float step,
                                   Variation initial)
{
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{baseID,5},name+" Base",
        juce::NormalisableRange<float>{minimum,maximum,step},(float)initial.base));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{amountID,5},name+" Variation",
        juce::NormalisableRange<float>{0,maximum-minimum,step},(float)initial.amount));
}

inline void migrateVariation(const juce::ValueTree& saved,juce::ValueTree& state,
                             const juce::String& oldMin,const juce::String& oldMax,
                             const juce::String& baseID,const juce::String& amountID,
                             double defaultMin,double defaultMax)
{
    const auto low=saved.getChildWithProperty("id",oldMin);
    const auto high=saved.getChildWithProperty("id",oldMax);
    const auto values=Variation::fromEndpoints((double)low.getProperty("value",defaultMin),
                                               (double)high.getProperty("value",defaultMax));
    auto add=[&](const juce::String& id,double value) {
        if (state.getChildWithProperty("id",id).isValid()) return;
        juce::ValueTree parameter("PARAM");
        parameter.setProperty("id",id,nullptr);
        parameter.setProperty("value",value,nullptr);
        state.appendChild(parameter,nullptr);
    };
    add(baseID,values.base);
    add(amountID,values.amount);
}

class ModulationParameters
{
public:
    static juce::String id(int slot,int control)
    {
        const char* names[]={"enabled","cc","valueBase","valueVariation","waitBase","waitVariation",
                             "glideBase","glideVariation"};
        return prefix(slot)+names[control];
    }

    static juce::String legacyID(int slot,int control)
    {
        const char* names[]={"enabled","cc","valueMin","valueMax","waitMin","waitMax","glideMin","glideMax"};
        return prefix(slot)+names[control];
    }

    static void migrate(const juce::ValueTree& saved,juce::ValueTree& state)
    {
        for (int slot=0;slot<4;++slot)
            for (int i=0;i<3;++i) {
                const int base=i*2+2;
                migrateVariation(saved,state,legacyID(slot,base),legacyID(slot,base+1),
                    id(slot,base),id(slot,base+1),initial[i].base-initial[i].amount,
                    initial[i].base+initial[i].amount);
            }
    }

    static void addTo(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
    {
        constexpr int defaultCCs[] = {1, 11, 2, 3};
        for (int slot = 0; slot < 4; ++slot) {
            const auto prefix = "Modulator " + juce::String(slot + 1) + " ";
            auto parameterID = [slot](int control) { return juce::ParameterID{id(slot, control), 2}; };
            layout.add(std::make_unique<juce::AudioParameterBool>(parameterID(0), prefix + "Enabled", false));
            layout.add(std::make_unique<juce::AudioParameterInt>(parameterID(1), prefix + "CC", 0, 119, defaultCCs[slot]));
            const char* controls[]={"Value","Wait","Glide"};
            for (int i=0;i<3;++i)
                addVariationParameters(layout,id(slot,i*2+2),id(slot,i*2+3),
                    prefix+controls[i],0,i==0 ? 127.f : 100.f,.5f,initial[i]);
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
            settings.lfos[i]={enabled,(int)cc,{read(2),read(3)},
                              {read(4)*.01,read(5)*.01},{read(6)*.01,read(7)*.01}};
        }
    }

    std::array<std::atomic<int>, 4> current{{-1, -1, -1, -1}};
    void updateReadouts(const generative::GenerativeEngine& engine)
    {
        for (size_t i = 0; i < current.size(); ++i)
            current[i].store(engine.lfoValue(i), std::memory_order_relaxed);
    }

private:
    static juce::String prefix(int slot) { return "lfo"+juce::String(slot+1)+"_"; }
    static constexpr Variation initial[]={{75,52},{35,10},{25,10}};
    std::array<std::array<std::atomic<float>*, 8>, 4> parameters{};
};
}
