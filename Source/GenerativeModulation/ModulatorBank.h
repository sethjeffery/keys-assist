// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "../GenerativePad/GenerativeEngine.h"

namespace modulator {
constexpr int controllerCount=120, maxNodes=128, envelopeTicks=960;
enum class Type { absent, random, lfo, envelope };
enum class Wave { sine, triangle, saw, square };
enum class Trigger { start, firstNote, everyNote };
inline constexpr const char* typeNames[]={"Random","LFO","Envelope"};
inline constexpr const char* waveNames[]={"Sine","Triangle","Saw","Square"};
inline constexpr const char* triggerNames[]={"Start","First note","Every note"};
inline constexpr const char* lengthNames[]={"1/4 bar","1/2 bar","1 bar","2 bars","3 bars","4 bars"};
inline constexpr double barLengths[]={.25,.5,1,2,3,4};

struct Node { int tick=0,value=0; };
struct Modulator {
    Type type=Type::absent;
    keys_assist::Variation value{63.5,63.5}, wait{35,10}, glide{25,10};
    Wave waveform=Wave::sine;
    int period=25, phaseDegrees=0;
    int lfoBase=0, lfoRange=127;
    bool lfoSync=false, randomSync=false;
    int envelopeLength=2;
    bool loop=true;
    Trigger trigger=Trigger::firstNote;
    int nodeCount=2;
    std::array<Node,maxNodes> nodes{{{0,0},{envelopeTicks,127}}};

    double waveformAt(double phase) const;
    int lfoEnd() const { return std::clamp(lfoBase+lfoRange,0,127); }

    std::pair<int,int> valueBounds() const {
        const auto [low,high]=value.bounds(0,127);
        return {(int)std::lround(low),(int)std::lround(high)};
    }

    generative::LfoSettings randomSettings(int cc) const {
        return {true,cc,value,{wait.base*.01,wait.amount*.01},{glide.base*.01,glide.amount*.01}};
    }
};

using Bank=std::array<Modulator,controllerCount>;

inline double waveformValue(Wave wave,double phase) {
    switch(wave) {
        case Wave::sine: return .5-.5*std::cos(6.283185307179586*phase);
        case Wave::triangle: return 1-std::abs(2*phase-1);
        case Wave::saw: return phase;
        case Wave::square: return phase<.5 ? 0 : 1;
    }
    return 0;
}
inline double lfoValue(const Modulator& mod,double phase) {
    phase+=mod.phaseDegrees/360.;
    return waveformValue(mod.waveform,phase-std::floor(phase));
}
inline double Modulator::waveformAt(double phase) const {
    return lfoBase+(lfoEnd()-lfoBase)*lfoValue(*this,phase);
}
inline double lfoSeconds(int period) {
    const double proportion=period*.01;
    return .1+59.9*proportion*proportion;
}
inline double lfoBeats(int period) {
    return generative::divisions[generative::divisionIndex(period*.01)].beats;
}
inline int envelopeValue(const Modulator& mod,double phase) {
    if (mod.nodeCount==0) return 0;
    const double tick=phase*envelopeTicks;
    const auto first=mod.nodes.begin(), end=first+mod.nodeCount;
    auto next=std::upper_bound(first,end,tick,[](double at,const Node& node) { return at<node.tick; });
    if (next==first) return first->value;
    const auto& left=*(next-1);
    if (next==end) return left.value;
    return (int)std::lround(left.value+(next->value-left.value)*(tick-left.tick)/(next->tick-left.tick));
}
}
