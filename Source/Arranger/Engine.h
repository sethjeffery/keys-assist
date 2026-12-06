// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace arranger {
constexpr int ppq=960, maxNotes=256, maxNodes=128;
// Per-note and per-section channel fields are retained only to read legacy state.
struct Note { int pitch=60,velocity=100,channel=1; int64_t start=0,duration=240; };
struct Node { int64_t tick=0; int value=64; };
struct Section {
    bool enabled=true;
    std::array<char,48> name{};
    int bars=1,trigger=-1,next=-1,count=0,nodeCount=0,cc=11,channel=1;
    std::array<Note,maxNotes> notes{};
    std::array<Node,maxNodes> nodes{};
};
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
    int active=0,queued=-1,lastCC=-1,lastTick=-1;
    double origin=0,boundary=0,expected=0,lastBar=4;
    bool running=false;
    template<class Emit> void flush(int sample,Emit emit) {
        for(auto& v:voices) if(v.active) { emit(sample,false,v.channel,v.pitch,0); v.active=false; }
        lastCC=-1; lastTick=-1;
    }
    template<class Emit> void select(int slot,double beat,double bar,const Song& song,int sample,Emit emit) {
        if(slot<0 || slot>=song.count || !song.sections[(size_t)slot].enabled) return;
        double elapsed=beat-origin;
        if(!running || song.transition==1 || (song.transition==0 && elapsed>=0 && elapsed<std::min(bar,2.0*bar/song.numerator)-1e-9)) {
            flush(sample,emit); active=slot; queued=-1;
            origin=running ? std::floor(beat/bar)*bar : beat;
        } else {
            queued=slot;
            double quantum=song.transition==2 ? 4.0/song.denominator : bar;
            // A trigger within 1e-9 quarter notes of a boundary belongs to that boundary.
            boundary=(std::floor((beat+1e-9)/quantum)+1)*quantum;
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
    int controller(double beat,double bar,const Section& s) const {
        if(s.nodeCount==0) return -1;
        double length=s.bars*bar*ppq;
        double tick=std::fmod(std::max(0.0,beat-origin)*ppq,length);
        const Node *a=&s.nodes[(size_t)s.nodeCount-1],*b=&s.nodes[0];
        double at=a->tick-length,bt=b->tick;
        for(int i=0;i<s.nodeCount;++i) {
            if(s.nodes[(size_t)i].tick<=tick) { a=&s.nodes[(size_t)i]; at=a->tick; }
            else { b=&s.nodes[(size_t)i]; bt=b->tick; break; }
            b=&s.nodes[0]; bt=b->tick+length;
        }
        return std::clamp((int)std::lround(a->value+(b->value-a->value)*(tick-at)/std::max(1.0,bt-at)),0,127);
    }
};
}
