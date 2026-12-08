// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
namespace arranger {
constexpr int ppq=960, maxNotes=256, maxNodes=128, maxLanes=8, ccCount=120;
// Per-note and per-section channel fields are retained only to read legacy state.
struct Note { int pitch=60,velocity=100,channel=1; int64_t start=0,duration=240; };
struct Node { int64_t tick=0; int value=64; };
struct CCLane {
    int cc=11,nodeCount=0;
    std::array<Node,maxNodes> nodes{};
};
struct Section {
    bool enabled=true;
    std::array<char,48> name{};
    int bars=1,trigger=-1,next=-1,count=0,channel=1,laneCount=0;
    std::array<Note,maxNotes> notes{};
    std::array<CCLane,maxLanes> lanes{};
};
inline void nameVerse(Section& section,int number) { std::snprintf(section.name.data(),section.name.size(),"Verse %d",number); }
struct Song {
    std::array<char,64> name{};
    std::array<Section,8> sections{};
    std::array<int,8> order{{0,1,2,3,4,5,6,7}};
    int count=1,numerator=4,denominator=4,grid=240,transition=0,transpose=0,channel=1;
    bool passNotes=true,passCC=true,manual=false,run=false;
    double offsetMs=0,tempo=120;
};
struct Engine {
    struct Voice { bool active=false; int pitch=0,channel=1; double end=0;int velocity=100; };
    std::array<Voice,maxNotes> voices{};
    int active=0,queued=-1,lastTick=-1;
    std::array<int,maxLanes> lastController{},lastCCValue{};
    double origin=0,boundary=0,lastBar=4,barGridOrigin=0;
    bool running=false;
    template<class Emit> void flush(int sample,Emit emit) {
        for(auto& v:voices) if(v.active) { emit(sample,false,v.channel,v.pitch,0); v.active=false; }
        lastCCValue.fill(-1); lastTick=-1;
    }
    template<class Emit> void select(int slot,double beat,double bar,const Song& song,int sample,Emit emit) {
        if(slot<0 || slot>=song.count || !song.sections[(size_t)slot].enabled) return;
        const double barStart=barGridOrigin+std::floor((beat-barGridOrigin+1e-9)/bar)*bar;
        const double elapsed=beat-barStart;
        const double meterBeat=4.0/song.denominator;
        if(!running || song.transition==1 || (song.transition==0 && elapsed<std::min(bar,2.0*meterBeat)-1e-9)) {
            flush(sample,emit); active=slot; queued=-1;
            origin=running ? barStart : beat;
        } else {
            queued=slot;
            double quantum=song.transition==2 ? meterBeat : bar;
            // A trigger within 1e-9 quarter notes of a boundary belongs to that boundary.
            boundary=barStart+(std::floor((elapsed+1e-9)/quantum)+1)*quantum;
        }
    }
    template<class Emit> void step(double beat,double bar,const Song& song,int sample,Emit emit) {
        if(beat+1e-9<origin) return;
        if(active>=song.count || !song.sections[(size_t)active].enabled) {
            flush(sample,emit); active=0; while(active<song.count-1 && !song.sections[(size_t)active].enabled)++active; origin=beat;
        }
        if(queued>=0 && (queued>=song.count || !song.sections[(size_t)queued].enabled))queued=-1;
        if(queued>=0 && beat+1e-9>=boundary) {
            flush(sample,emit); active=std::min(queued,song.count-1); queued=-1; origin=boundary;
        }
        const auto* section=&song.sections[(size_t)active];
        double length=section->bars*bar;
        if(beat-origin+1e-9>=length && section->next>=0 && section->next<song.count && song.sections[(size_t)section->next].enabled) {
            double nextOrigin=origin+length;
            flush(sample,emit); active=section->next; origin=nextOrigin;
            section=&song.sections[(size_t)active]; length=section->bars*bar;
        }
        for(auto& v:voices) if(v.active && beat+1e-9>=v.end) {
            emit(sample,false,v.channel,v.pitch,0); v.active=false;
        }
        double phase=std::fmod(std::max(0.0,beat-origin),length);
        int tick=(int)std::floor(phase*ppq+1e-7);
        if(tick==lastTick) return;
        bool restart=lastTick<0;
        int previous=lastTick; lastTick=tick;
        for(int i=0;i<section->count;++i) {
            const auto& n=section->notes[(size_t)i];
            bool crossed=previous<=tick ? n.start>previous && n.start<=tick : n.start>previous || n.start<=tick;
            if(restart) crossed=n.start<=tick && n.start+n.duration>tick;
            if(!crossed || n.start>=length*ppq) continue;
            int pitch=n.pitch+song.transpose;
            if(pitch<0 || pitch>127)continue;
            // MIDI 1 has no per-note IDs: repeated pitches use cut-and-retrigger.
            for(auto& v:voices) if(v.active && v.pitch==pitch && v.channel==song.channel) {
                emit(sample,false,v.channel,v.pitch,0); v.active=false;
            }
            for(auto& v:voices) if(!v.active) {
                v={true,pitch,song.channel,beat+(n.start+n.duration-phase*ppq)/ppq,n.velocity};
                emit(sample,true,song.channel,pitch,n.velocity); break;
            }
        }
    }
    int controller(double beat,double bar,int bars,const CCLane& lane) const {
        const double length=bars*bar*ppq;
        const auto first=lane.nodes.begin();
        // Shorter loops hide later points without removing them from the arrangement.
        const auto end=std::lower_bound(first,first+lane.nodeCount,length,
            [](const Node& node,double tick){return node.tick<tick;});
        if(first==end) return -1;
        const double tick=std::fmod(std::max(0.0,beat-origin)*ppq,length);
        const auto next=std::upper_bound(first,end,tick,
            [](double position,const Node& node){return position<node.tick;});
        const auto a=next==first ? end-1 : next-1;
        const auto b=next==end ? first : next;
        const double at=a->tick-(next==first ? length : 0);
        const double bt=b->tick+(next==end ? length : 0);
        return std::clamp((int)std::lround(a->value+(b->value-a->value)*(tick-at)/std::max(1.0,bt-at)),0,127);
    }
};
}
