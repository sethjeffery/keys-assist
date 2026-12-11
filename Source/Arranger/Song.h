// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <cstdio>

namespace arranger {
constexpr int ppq=960, maxNotes=256, maxNodes=128, maxLanes=8, ccCount=120;
inline constexpr int64_t maxPatternTicks=64*32*ppq;
struct Note { int pitch=60,velocity=100; int64_t start=0,duration=240; };
struct Node { int64_t tick=0; int value=64; };
struct CCLane {
    int cc=11,nodeCount=0;
    std::array<Node,maxNodes> nodes{};
};
struct Section {
    bool enabled=true;
    std::array<char,48> name{};
    int bars=1,trigger=-1,next=-1,count=0,laneCount=0;
    std::array<Note,maxNotes> notes{};
    std::array<CCLane,maxLanes> lanes{};
};
inline void nameVerse(Section& section,int number) { std::snprintf(section.name.data(),section.name.size(),"Verse %d",number); }
struct Song {
    std::array<char,64> name{};
    std::array<Section,8> sections{};
    std::array<int,8> order{{0,1,2,3,4,5,6,7}};
    int count=1,grid=240,transition=0,transpose=0,channel=1;
    bool passNotes=false,passCC=true,manual=false,run=false;
    double offsetMs=0,tempo=120,fadeIn=0;
};

void validateSong(Song&);
}
