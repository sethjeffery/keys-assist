// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativeEngine.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <tuple>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAILED %s:%d: %s\n",__FILE__,__LINE__,#x); std::exit(1); } } while(false)
using namespace generative;
using Timed=std::tuple<int64_t,int,int,int>;
static std::vector<Timed> sequence(Settings settings,int block,int seconds=600) {
    GenerativeEngine e; e.prepare(1000);
    std::vector<Timed> result;
    int64_t cursor=0;
    auto sink=[&](Event event) { CHECK(event.offset>=0 && event.offset<block); result.emplace_back(cursor+event.offset,event.status,event.data1,event.data2); };
    while (cursor<seconds*1000) {
        int frames=std::min<int64_t>(block,seconds*1000-cursor);
        e.process(frames,0,settings,true,sink); cursor+=frames; CHECK(e.activeCount()<=pitchCount);
    }
    e.stop(0,sink); CHECK(e.activeCount()==0);
    return result;
}
static int noteCount(const std::vector<Timed>& events) { int n=0; for (auto [t,s,p,v]:events) n+=(s&0xf0)==0x90; return n; }
int main() {
    {
        LfoSettings settings;
        settings.value={5,10};
        settings.wait={1./12,.5};
        settings.glide={4./12,.5};
        RandomCurve curve;
        RandomGenerator rng, expected;
        rng.reset(42);
        expected.reset(42);
        const auto samples=[](double seconds) { return std::llround(seconds*1000); };
        CHECK(curve.valueAt(0,settings,true,120,rng,samples)==5);
        CHECK(curve.target==15*expected.next());
        CHECK(curve.retarget==250 && curve.end==500);
    }

    for (bool modulated : {false,true}) {
        Settings fade;
        fade.fadeIn=.2;
        fade.pitches=fade.locked=1;
        fade.lfos[0].enabled=modulated;
        fade.lfos[0].value={80,0};
        GenerativeEngine engine;
        engine.prepare(1000);
        std::vector<Timed> events;
        auto sink=[&](Event e) { events.emplace_back(e.offset,e.status,e.data1,e.data2); };
        for (int start : {0,300}) {
            events.clear();
            engine.process(100,start,fade,true,sink);
            engine.process(101,start+100,fade,true,sink);
            CHECK((events.front()==Timed{start,0xb0,11,0}));
            const int full=modulated ? 80 : 127;
            CHECK(std::find(events.begin(),events.end(),Timed{start+75,0xb0,11,(int)std::lround(full*.375)})!=events.end());
            CHECK((events.back()==Timed{start+200,0xb0,11,full}));
            engine.process(0,start+201,fade,false,sink);
        }
        events.clear();
        engine.process(100,0,fade,true,sink);
        events.clear();
        engine.process(500,0,fade,false,sink,true);
        CHECK(!engine.isRunning() && engine.activeCount()==0);
        const int full=modulated ? 80 : 127;
        CHECK(events.size()==1 && std::get<1>(events.front())==0x80);
        events.clear();
        engine.process(500,0,fade,false,sink,true);
        CHECK(events.empty());
        engine.process(201,0,fade,true,sink);
        CHECK((events.front()==Timed{0,0xb0,11,0}));
        CHECK((events.back()==Timed{200,0xb0,11,full}));

        engine.requestReset();
        engine.process(100,0,fade,true,sink);
        engine.process(0,0,fade,false,sink,true);
        fade.fadeIn=0;
        events.clear();
        engine.process(100,0,fade,true,sink);
        CHECK((events.front()==Timed{0,0xb0,11,full}));
    }
    constexpr int intervals[2][5]={{0,2,4,7,9},{0,3,5,7,10}};
    for (int scale=0;scale<2;++scale) for (int root=0;root<12;++root) {
        for (int n=0;n<128;++n) {
            bool expected=false; for (int interval:intervals[scale]) expected|=((n-root+120)%12)==interval;
            CHECK(ScaleEngine::contains(n,root,scale)==expected);
        }
        for (int lo=0;lo<128;++lo) for (int hi=lo;hi<128;hi+=17) {
            std::array<int,128> notes{}; int count=ScaleEngine::notes(root,scale,lo,hi,notes);
            for (int i=0;i<count;++i) { CHECK(notes[(size_t)i]>=lo && notes[(size_t)i]<=hi); CHECK(ScaleEngine::contains(notes[(size_t)i],root,scale)); }
        }
    }
    CHECK(!ScaleEngine::contains(-1,0,0)); CHECK(!ScaleEngine::contains(128,0,0));
    // Jump limits apply in both chord and independent movement, with a sparse fallback.
    for (bool chord : {false,true}) {
        Settings jump;
        jump.pitches=(uint64_t{1}<<pitchCount)-1;
        jump.densityMin=jump.densityMax=1;
        jump.movementMin=jump.movementMax=.1;
        jump.chordMovement=chord;
        for (double bias : {0.,.5,1.}) {
            jump.jumpBias=bias;
            int previous=-1, largest=0;
            for (auto [time,status,pitch,velocity]:sequence(jump,127,30)) if ((status&0xf0)==0x90) {
                if (previous>=0) {
                    const int distance=std::abs(pitch-previous);
                    CHECK(distance<=1+(int)std::lround(bias*(pitchCount-2)));
                    largest=std::max(largest,distance);
                }
                previous=pitch;
            }
            if (bias==1.) CHECK(largest>30);
        }
        jump.jumpBias=0;
        jump.pitches=1 | (uint64_t{1}<<(pitchCount-1));
        CHECK(noteCount(sequence(jump,127,3))==30);
    }
    for (bool chord : {false,true}) for (auto range : {std::pair{90,110},std::pair{1,127},std::pair{64,64},std::pair{110,90}}) {
        Settings velocity;
        velocity.pitches=0xfff; velocity.locked=1; velocity.chordMovement=chord;
        velocity.movementMin=velocity.movementMax=.1;
        velocity.velocityMin=range.first; velocity.velocityMax=range.second;
        int lowest=128, highest=0;
        for (auto [time,status,pitch,value]:sequence(velocity,127,30)) if ((status&0xf0)==0x90) {
            CHECK(value>=std::min(range.first,range.second) && value<=std::max(range.first,range.second));
            lowest=std::min(lowest,value); highest=std::max(highest,value);
        }
        CHECK(lowest==std::min(range.first,range.second));
        CHECK(highest==std::max(range.first,range.second));
    }
    Settings s;
    s.pitches=0xfff;
    s.locked=1;
    s.movementMin=2;
    s.movementMax=4;
    s.densityMin=2;
    s.densityMax=4;
    const auto events=sequence(s,127,60);
    CHECK(events==sequence(s,511,60));
    CHECK(events==sequence(s,1,60));
    int active[48]{}, droneOns=0, droneOffs=0;
    int64_t lastChord=-1;
    int chordSize=0;
    for (auto [time,status,pitch,velocity]:events) {
        if ((status&0xf0)==0x90) {
            CHECK(pitch>=36 && pitch<48 && velocity>=90 && velocity<=110);
            CHECK(active[pitch-36]++==0);
            if (pitch==36) { ++droneOns; continue; }
            if (time!=lastChord) {
                if (lastChord>=0) {
                    CHECK(time-lastChord>=2000 && time-lastChord<=4000);
                    CHECK(chordSize>=2 && chordSize<=4);
                }
                lastChord=time;
                chordSize=0;
            }
            ++chordSize;
        } else if ((status&0xf0)==0x80) {
            CHECK(active[pitch-36]--==1);
            if (pitch==36) { ++droneOffs; CHECK(time==60000); }
        }
    }
    CHECK(droneOns==1 && droneOffs==1);
    for (auto count:active) CHECK(count==0);
    s.seed=2;
    CHECK(sequence(s,127,60)!=events);
    GenerativeEngine e; e.prepare(1000);
    std::vector<Event> out; auto sink=[&](Event v){out.push_back(v);};
    for (int cycle=0;cycle<100;++cycle) {
        e.process(64,0,s,true,sink); e.process(64,0,s,false,sink); CHECK(!e.isRunning()); CHECK(e.activeCount()==0);
    }
    s.pitches=1;
    s.locked=1;
    e.process(64,0,s,true,sink);
    CHECK(e.activeCount()==1);
    s.pitches=3;
    out.clear();
    e.process(64,0,s,true,sink);
    CHECK(e.activeCount()==1);
    for (const auto& event:out) CHECK((event.status&0xf0)!=0x80);
    e.input(0x90,36,90,0,sink); CHECK(e.activeCount()==0);
    e.process(64,0,s,true,sink); CHECK(e.activeCount()==0);
    e.input(0x80,36,0,0,sink); e.process(64,0,s,true,sink); CHECK(e.activeCount()==1);
    e.prepare(48000); e.process(64,0,s,false,sink); CHECK(e.activeCount()==0);
    for (int base:{10,117}) {
        s=Settings{}; s.lfos[0]={true,11,{(double)base,10},{.3,.2},{.3,.2}}; s.lfos[1]={true,1,{(double)base,10},{.3,.2},{.3,.2}};
        int last11=-1,last7=-1;
        auto events=sequence(s,127);
        for (auto [t,status,controller,value]:events) if ((status&0xf0)==0xb0) {
            CHECK(value>=base-10 && value<=base+10);
            auto& last=controller==11 ? last11:last7;
            // The last event is an explicit restore on stop, even if unchanged.
            if (t<600000) CHECK(value!=last);
            last=value;
        }
        CHECK(last11==base && last7==base);
    }
    s.lfos={};
    for (auto [t,status,n,v]:sequence(s,127)) CHECK((status&0xf0)!=0xb0);
    s=Settings{}; s.pitches=(uint64_t{1}<<4)|(uint64_t{1}<<25); s.locked=s.pitches;
    for (int i=0;i<4;++i) s.lfos[(size_t)i]={true,i+1,{70,30}};
    const auto drone=sequence(s,127,120);
    CHECK(noteCount(drone)==2);
    bool controllers[5]{};
    for (auto [t,status,n,v]:drone) if ((status&0xf0)==0xb0 && n>=1 && n<=4) controllers[n]=true;
    for (int cc=1;cc<=4;++cc) CHECK(controllers[cc]);
    // At 120 BPM hold an eighth note for 250 ms, then rest a quarter note for 500 ms.
    s=Settings{}; s.pitches=1; s.lfos={}; s.sync=true; s.bpm=120;
    s.movementMin=s.movementMax=.1+59.9/12;
    s.spaceMin=s.spaceMax=60.0*5/13;
    s.densityMin=s.densityMax=1;
    auto synced=sequence(s,127,2);
    CHECK(synced==sequence(s,511,2));
    CHECK(std::get<0>(synced[0])==0 && std::get<0>(synced[1])==250);
    CHECK(std::get<0>(synced[2])==750 && std::get<0>(synced[3])==1000);
    s.bpm=60;
    synced=sequence(s,127,2);
    CHECK(std::get<0>(synced[1])==500 && std::get<0>(synced[2])==1500);
    // Fixed ranges still stagger independent notes and leave a rest for each voice.
    s=Settings{}; s.chordMovement=false; s.pitches=7; s.locked=1; s.lfos={};
    s.densityMin=s.densityMax=2; s.movementMin=s.movementMax=1; s.spaceMin=s.spaceMax=.25;
    const auto independent=sequence(s,127,4);
    CHECK(independent==sequence(s,511,4));
    const int64_t expectedOn[]={0,500,1250,1750,2500,3000,3750};
    const int64_t expectedOff[]={1000,1500,2250,2750,3500,4000,4000};
    size_t starts=0, ends=0;
    for (auto [time,status,pitch,velocity]:independent) {
        if (pitch==36) {
            CHECK(time==((status&0xf0)==0x90 ? 0 : 4000));
        } else if ((status&0xf0)==0x90) {
            CHECK(starts<std::size(expectedOn) && time==expectedOn[starts++]);
        } else {
            CHECK(ends<std::size(expectedOff) && time==expectedOff[ends++]);
        }
    }
    CHECK(starts==std::size(expectedOn) && ends==std::size(expectedOff));
    GenerativeEngine live;
    live.prepare(1000);
    live.process(64,0,s,true,sink);
    s.chordMovement=true;
    out.clear();
    live.process(64,0,s,true,sink);
    for (auto event:out) CHECK(event.data1!=36);
    s.chordMovement=false;
    out.clear();
    live.process(64,0,s,true,sink);
    for (auto event:out) CHECK(event.data1!=36);
    s.locked=0;
    out.clear();
    live.process(64,0,s,true,sink);
    CHECK(!out.empty() && out.front().status==0x80 && out.front().data1==36);
    // A zero-space melody alternates when two pitches are available, in either mode.
    for (bool chord:{false,true}) {
        s=Settings{}; s.chordMovement=chord; s.lfos={};
        s.densityMin=s.densityMax=1; s.movementMin=s.movementMax=.1;
        const auto highPitch=uint64_t{1}<<(pitchCount-1);
        s.pitches=highPitch | (highPitch>>1);
        int previous=-1;
        const auto melody=sequence(s,127,3);
        CHECK(noteCount(melody)==30);
        for (auto [time,status,pitch,value]:melody) if ((status&0xf0)==0x90) {
            CHECK(pitch==94 || pitch==95);
            CHECK(pitch!=previous);
            previous=pitch;
        }
        s.pitches=highPitch;
        const auto onePitch=sequence(s,127,3);
        CHECK(noteCount(onePitch)==30);
        for (auto [time,status,pitch,value]:onePitch) CHECK(pitch==95);
    }
    // An hour's scheduling has bounded ownership and paired notes.
    s=Settings{}; s.pitches=0xfff; s.movementMin=1; s.movementMax=4; auto hour=sequence(s,8192,3600); CHECK(hour.size()<60000);
    std::puts("Generative Pad engine tests passed: scales, boundaries, deterministic/block-invariant timing, drone locks, ranges, pairing, lifecycle, collisions, hour soak");
}
