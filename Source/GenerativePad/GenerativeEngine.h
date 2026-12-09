// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "../Shared/ExpressionFade.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace generative {
inline constexpr int firstPitch=36;
inline constexpr int pitchCount=60;
inline constexpr int endPitch=firstPitch+pitchCount;
struct Division { const char* name; double beats; };
inline constexpr Division divisions[]={
    {"1/8T",1.0/3},{"1/8",.5},{"1/4T",2.0/3},{"1/8D",.75},
    {"1/4",1},{"1/2T",4.0/3},{"1/4D",1.5},{"1/2",2},
    {"1/2D",3},{"1",4},{"2",8},{"4",16},{"8",32}
};
inline constexpr int divisionCount=(int)(sizeof(divisions)/sizeof(divisions[0]));
inline int divisionIndex(double proportion,bool allowZero=false) {
    return (int)std::lround(std::clamp(proportion,0.,1.)*(divisionCount-1+(int)allowZero))-(int)allowZero;
}
struct LfoSettings {
    bool enabled=false;
    int cc=11, minimum=23, maximum=127;
    float waitMin=.25f, waitMax=.45f, glideMin=.15f, glideMax=.35f;
    int restingValue() const { return (minimum+maximum+1)/2; }
};
struct Settings {
    int channel=1, tonic=2, seed=1, densityMin=1, densityMax=3;
    double movementMin=5, movementMax=15, spaceMin=0, spaceMax=0;
    bool sync=false, chordMovement=true;
    double bpm=120, jumpBias=.5, fadeIn=0;
    int velocityMin=90, velocityMax=110;
    uint64_t pitches=0, locked=0;
    std::array<LfoSettings,4> lfos{{{true},{},{},{}}};

};
struct ScaleEngine {
    static int degree(int note,int root,int scale) {
        constexpr int intervals[2][5]={{0,2,4,7,9},{0,3,5,7,10}};
        if (note<0 || note>127) return -1;
        const auto pitch=((note-root)%12+12)%12;
        for (int i=0;i<5;++i) if (pitch==intervals[scale==1][i]) return i;
        return -1;
    }
    static bool contains(int note,int root,int scale) { return degree(note,root,scale)>=0; }
    static int notes(int root,int scale,int low,int high,std::array<int,128>& result) {
        low=std::clamp(low,0,127); high=std::clamp(high,0,127);
        if (low>high) std::swap(low,high);
        int count=0;
        for (int n=low;n<=high;++n) if (contains(n,root,scale)) result[(size_t)count++]=n;
        return count;
    }
};
class RandomGenerator {
public:
    void reset(int seed) { state=(uint32_t)seed+0x9e3779b9u; if (!state) state=1; }
    double next() { state^=state<<13; state^=state>>17; state^=state<<5; return (double)state/4294967296.0; }
private:
    uint32_t state=1;
};
inline double syncedDuration(int low,int high,double bpm,RandomGenerator& rng) {
    const int index=low+(int)(rng.next()*(high-low+1));
    return index<0 ? 0.0 : divisions[index].beats*60/bpm;
}
inline double randomWaitSeconds(double value) { return .25+59.75*value*value; }
inline double randomGlideSeconds(double value) { return .15+7.85*value*value; }

struct RandomCurve {
    double from=0,target=0;
    int64_t start=0,end=0,retarget=0;
    int last=-1;

    template<class Samples>
    int valueAt(int64_t clock,const LfoSettings& settings,bool sync,double bpm,
                RandomGenerator& rng,Samples samples) {
        const double t=std::clamp((double)(clock-start)/(double)std::max<int64_t>(1,end-start),0.,1.);
        const double level=last<0 ? settings.restingValue() : from+(target-from)*t*t*(3-2*t);
        if (clock>=retarget) {
            from=level;
            auto choose=[&](double low,double high) { return low+(high-low)*rng.next(); };
            target=choose(settings.minimum,settings.maximum);
            const double glide=choose(settings.glideMin,settings.glideMax);
            const double wait=choose(settings.waitMin,settings.waitMax);
            start=clock;
            end=clock+samples(sync
                ? syncedDuration(divisionIndex(settings.glideMin),divisionIndex(settings.glideMax),bpm,rng)
                : randomGlideSeconds(glide));
            retarget=clock+samples(sync
                ? syncedDuration(divisionIndex(settings.waitMin),divisionIndex(settings.waitMax),bpm,rng)
                : randomWaitSeconds(wait));
        }
        return std::clamp((int)std::lround(level),settings.minimum,settings.maximum);
    }

    void rescale(int64_t clock,double ratio) {
        auto time=[&](int64_t at) { return clock+(int64_t)std::llround((double)(at-clock)*ratio); };
        start=time(start);
        end=time(end);
        retarget=std::max(clock,time(retarget));
    }
};

struct Event { int offset, status, data1, data2; };
struct Voice { int pitch=-1, channel=1; bool sustained=false; int velocity=0; };
class GenerativeEngine {
public:
    void seedStarts(int seed) { starts.reset(seed); }
    void prepare(double rate) {
        sampleRate=std::isfinite(rate) && rate>0 ? rate:44100;
        requestReset();
    }
    void requestReset() { restartPending=true; }
    int activeCount() const { int n=0; for (auto v:voices) n+=v.pitch>=0; return n; }
    const std::array<Voice,pitchCount>& activeNotes() const { return voices; }
    bool isRunning() const { return running; }
    int lfoValue(size_t i) const { return curves[i].last; }
    int64_t time() const { return clock; }
    bool isInputRelease(int status,int pitch,int value) const {
        const int type=status&0xf0;
        if (pitch<0 || pitch>127) return false;
        if (type==0x80 || (type==0x90 && value==0)) return held[(size_t)(status&15)][(size_t)pitch]>0;
        return type==0xb0 && pitch==64 && value<64;
    }
    // Called before forwarding a performer's note. Transfer pitch ownership to the performer.
    template<class Sink> void input(int status,int pitch,int velocity,int offset,Sink&& emit) {
        const int channel=(status&15)+1, type=status&0xf0;
        if (pitch<0 || pitch>127) return;
        auto& count=held[(size_t)(channel-1)][(size_t)pitch];
        if (type==0x90 && velocity>0) {
            for (auto& voice:voices) if (voice.pitch==pitch && voice.channel==channel) {
                release(voice,offset,emit);
            }
            count=(uint16_t)std::min(65535,(int)count+1);
        } else if (type==0x80 || (type==0x90 && velocity==0)) {
            if (count) --count;
        } else if (type==0xb0 && (pitch==120 || pitch==123)) {
            held[(size_t)(channel-1)].fill(0);
            for (auto& voice:voices) if (voice.channel==channel) release(voice,offset,emit);
        }
    }
    template<class Sink> void process(int frames,int offset,Settings next,bool enabled,Sink&& emit,bool holdOnStop=false) {
        const bool restart=restartPending || config.channel!=next.channel || config.seed!=next.seed;
        const bool replaceExpression=enabled && next.fadeIn>0 && config.channel==next.channel;
        if (running && (!enabled || restart)) {
            const bool holdFade=holdOnStop && !enabled && fadeEnd>0 && clock<=fadeEnd;
            if (holdFade) {
                const auto expression=std::find_if(config.lfos.begin(),config.lfos.end(),
                    [](const auto& lfo) { return lfo.enabled && lfo.cc==keys_assist::expressionCC; });
                heldExpression.hold(config.channel,expression==config.lfos.end() ? 127 : expression->restingValue());
            }
            stop(offset,emit,holdFade || replaceExpression);
        }
        if (running) for (size_t i=0;i<curves.size();++i) {
            const auto& old=config.lfos[i];
            const auto& updated=next.lfos[i];
            if (old.enabled && (!updated.enabled || old.cc!=updated.cc)) {
                const bool stillAssigned=std::any_of(next.lfos.begin(),next.lfos.end(),
                    [&](const auto& lfo) { return lfo.enabled && lfo.cc==old.cc; });
                if (!stillAssigned && !(old.cc==11 && fadeEnd>0 && clock<=fadeEnd))
                    emitCC(old.cc,old.restingValue(),offset,emit);
            }
            if (old.enabled!=updated.enabled || old.cc!=updated.cc) curves[i]={};
        }
        const bool selectionChanged=config.pitches!=next.pitches || config.locked!=next.locked;
        if (running && config.sync && next.sync && std::abs(config.bpm-next.bpm)>.001) {
            const double ratio=config.bpm/next.bpm;
            auto rescale=[&](int64_t time) { return clock+(int64_t)std::llround((double)(time-clock)*ratio); };
            if (nextNote!=INT64_MAX) nextNote=std::max(clock,rescale(nextNote));
            for (auto& lane:lanes) lane.due=std::max(clock,rescale(lane.due));
            for (auto& curve:curves) if (curve.last>=0) {
                curve.rescale(clock,ratio);
            }
            nextExpression=clock;
        }
        const bool movementChanged=running && (config.chordMovement!=next.chordMovement || config.tonic!=next.tonic);
        const int oldDensityMax=config.densityMax;
        config=next; restartPending=false;
        if (enabled && !running) {
            running=true;
            clock=nextExpression=0;
            random.reset(config.seed ? config.seed : (int)(starts.next()*2147483647));
            modulation.reset((int)(random.next()*2147483647));
            velocities=random;
            fadeEnd=keys_assist::fadeSamples(config.fadeIn,sampleRate);
            standaloneExpression=-1;
            heldExpression.resume(config.channel,fadeEnd>0,[&](int channel,int level) {
                emit(Event{offset,0xb0+channel-1,keys_assist::expressionCC,level});
            });
            if (fadeEnd>0) emitCC(11,0,offset,emit);
            resetMovement();
        }
        if (!running) return;
        if (movementChanged) {
            for (auto& voice:voices) if (voice.pitch>=0 && !voice.sustained) release(voice,offset,emit);
            resetMovement();
        } else if (!config.chordMovement && config.densityMax<oldDensityMax) {
            for (int i=config.densityMax;i<oldDensityMax;++i) {
                auto& lane=lanes[(size_t)i];
                if (lane.pitch>=0) release(voices[(size_t)(lane.pitch-firstPitch)],offset,emit);
                lane={clock};
            }
        }
        if (selectionChanged) {
            for (size_t i=0;i<voices.size();++i) {
                auto& voice=voices[i];
                if (voice.pitch<0) continue;
                const auto bit=uint64_t{1}<<i;
                if (!(config.pitches & bit)) release(voice,offset,emit);
                else if (config.locked & bit) {
                    voice.sustained=true;
                    detachLane(voice.pitch);
                } else if (voice.sustained && !config.chordMovement) {
                    release(voice,offset,emit);
                } else {
                    voice.sustained=false;
                }
            }
        }
        if (!config.chordMovement) refreshNextLane();
        if (frames<=0) return;
        syncLocked(offset,emit);
        const auto begin=clock, end=clock+frames;
        while (std::min(nextNote,nextExpression)<end) {
            clock=std::min(nextNote,nextExpression);
            const int at=offset+(int)(clock-begin);
            if (nextNote==clock) {
                if (config.chordMovement) generate(at,emit);
                else advanceLanes(at,emit);
            }
            if (nextExpression==clock) updateExpression(at,emit);
        }
        clock=end;
    }
    template<class Sink> void stop(int offset,Sink&& emit,bool keepExpression=false) {
        for (auto& v:voices) if (v.pitch>=0) release(v,offset,emit);
        if (running) for (const auto& lfo:config.lfos)
            if (lfo.enabled && !(keepExpression && lfo.cc==11)) emitCC(lfo.cc,lfo.restingValue(),offset,emit);
        if (running && !keepExpression && standaloneExpression>=0 && standaloneExpression<127)
            emitCC(11,127,offset,emit);
        running=false;
        curves={};
    }
private:
    Settings config;
    RandomGenerator random, starts, modulation, velocities;
    std::array<RandomCurve,4> curves{};
    std::array<Voice,pitchCount> voices{};
    struct Lane { int64_t due=0; int pitch=-1; };
    std::array<Lane,8> lanes{};
    std::array<std::array<uint16_t,128>,16> held{};
    double sampleRate=44100;
    int64_t clock=0,nextNote=0,nextExpression=0;
    int64_t fadeEnd=0;
    keys_assist::HeldExpression heldExpression;
    int standaloneExpression=-1;
    int lastMovingPitch=-1;
    bool running=false,restartPending=true,notesOn=false;
    int64_t samples(double seconds) const { return std::max<int64_t>(1,(int64_t)std::llround(seconds*sampleRate)); }
    double between(double low,double high) { return low+(high-low)*random.next(); }
    double syncedTime(int low,int high,RandomGenerator& rng) const {
        return syncedDuration(low,high,config.bpm,rng);
    }
    double duration() {
        return config.sync
            ? syncedTime(divisionIndex((config.movementMin-.1)/59.9),divisionIndex((config.movementMax-.1)/59.9),random)
            : between(config.movementMin,config.movementMax);
    }
    double rest() {
        return config.sync
            ? syncedTime(divisionIndex(config.spaceMin/60,true),divisionIndex(config.spaceMax/60,true),random)
            : between(config.spaceMin,config.spaceMax);
    }
    int density() {
        return config.densityMin+(int)(random.next()*(config.densityMax-config.densityMin+1));
    }
    void detachLane(int pitch) {
        for (auto& lane:lanes) if (lane.pitch==pitch) lane.pitch=-1;
    }
    void resetMovement() {
        notesOn=false;
        lastMovingPitch=-1;
        nextNote=clock;
        lanes.fill({clock});
        if (!config.chordMovement) for (int i=1;i<config.densityMax;++i) {
            double delay=duration()*i/config.densityMax;
            if (config.sync) {
                const double tick=5/config.bpm;
                delay=std::max(1.,std::round(delay/tick))*tick;
            }
            lanes[(size_t)i].due=clock+samples(delay);
        }
    }
    void refreshNextLane() {
        nextNote=INT64_MAX;
        for (int i=0;i<config.densityMax;++i)
            nextNote=std::min(nextNote,std::max(clock,lanes[(size_t)i].due));
    }
    int gatherCandidates(std::array<int,pitchCount>& candidates) const {
        int count=0;
        for (int i=0;i<pitchCount;++i) {
            const auto bit=uint64_t{1}<<i;
            if ((config.pitches & bit) && !(config.locked & bit) && voices[(size_t)i].pitch<0
                && held[(size_t)(config.channel-1)][(size_t)(firstPitch+i)]==0)
                candidates[(size_t)count++]=i;
        }
        const bool noSpace=config.sync ? divisionIndex(config.spaceMax/60,true)<0 : config.spaceMax<=0;
        if (count>1 && config.densityMax==1 && noSpace) {
            for (int i=0;i<count;++i) if (candidates[(size_t)i]+firstPitch==lastMovingPitch) {
                candidates[(size_t)i]=candidates[(size_t)--count];
                break;
            }
        }
        return count;
    }
    int chooseCandidate(const std::array<int,pitchCount>& candidates,int count) {
        std::array<int,pitchCount> allowed{};
        int allowedCount=0, nearest=128;
        const int limit=1+(int)std::lround(std::clamp(config.jumpBias,0.,1.)*(pitchCount-2));
        for (int i=0;i<count;++i) {
            const int distance=lastMovingPitch<0 ? 0 : std::abs(candidates[(size_t)i]+firstPitch-lastMovingPitch);
            nearest=std::min(nearest,distance);
            if (distance<=limit) allowed[(size_t)allowedCount++]=i;
        }
        // Sparse selections still move to the nearest available pitch.
        if (!allowedCount) for (int i=0;i<count;++i)
            if (std::abs(candidates[(size_t)i]+firstPitch-lastMovingPitch)==nearest)
                allowed[(size_t)allowedCount++]=i;
        return allowed[(size_t)(random.next()*allowedCount)];
    }
    template<class Sink> void advanceLanes(int at,Sink& emit) {
        for (int i=0;i<config.densityMax;++i) {
            auto& lane=lanes[(size_t)i];
            if (lane.due>clock) continue;
            if (lane.pitch>=0) {
                release(voices[(size_t)(lane.pitch-firstPitch)],at,emit);
                const double silence=rest();
                if (silence>0) {
                    lane.due=clock+samples(silence);
                    continue;
                }
            }
            std::array<int,pitchCount> candidates;
            const int count=gatherCandidates(candidates);
            if (i<density() && count>0) {
                const int selected=candidates[(size_t)chooseCandidate(candidates,count)];
                startVoice(selected,false,at,emit);
                lane.pitch=firstPitch+selected;
            }
            lane.due=clock+samples(duration());
        }
        refreshNextLane();
    }
    template<class Sink> void release(Voice& v,int at,Sink& emit) {
        emit(Event{at,0x80+v.channel-1,v.pitch,0});
        detachLane(v.pitch);
        v.pitch=-1;
    }
    template<class Sink> void emitCC(int cc,int value,int at,Sink& emit) {
        const int output=std::clamp(value,0,127);
        emit(Event{at,0xb0+config.channel-1,cc,output});
    }
    template<class Sink> void startVoice(int index,bool sustained,int at,Sink& emit) {
        auto& voice=voices[(size_t)index];
        voice={firstPitch+index,config.channel,sustained};
        if (!sustained) lastMovingPitch=voice.pitch;
        const int low=std::clamp(std::min(config.velocityMin,config.velocityMax),1,127);
        const int high=std::clamp(std::max(config.velocityMin,config.velocityMax),1,127);
        voice.velocity=low+(int)(velocities.next()*(high-low+1));
        emit(Event{at,0x90+voice.channel-1,voice.pitch,voice.velocity});
    }
    template<class Sink> void syncLocked(int at,Sink& emit) {
        uint64_t pending=config.locked & config.pitches;
        if (pending==0) return;
        for (int i=0;i<pitchCount;++i) {
            if ((pending & (uint64_t{1}<<i)) && voices[(size_t)i].pitch<0
                && held[(size_t)(config.channel-1)][(size_t)(firstPitch+i)]==0)
                startVoice(i,true,at,emit);
        }
    }
    template<class Sink> void generate(int at,Sink& emit) {
        if (notesOn) {
            for (auto& voice:voices) if (voice.pitch>=0 && !voice.sustained) release(voice,at,emit);
            const double silence=rest();
            notesOn=false;
            if (silence>0) {
                nextNote=clock+samples(silence);
                return;
            }
        }
        std::array<int,pitchCount> candidates{};
        int count=gatherCandidates(candidates);
        const int target=density();
        for (int i=0;i<target && count>0;++i) {
            const int selected=chooseCandidate(candidates,count);
            startVoice(candidates[(size_t)selected],false,at,emit);
            candidates[(size_t)selected]=candidates[(size_t)--count];
        }
        notesOn=true;
        nextNote=clock+samples(duration());
    }
    template<class Sink> void updateExpression(int at,Sink& emit) {
        nextExpression=clock+samples(keys_assist::fadeUpdateSeconds);
        if (clock<fadeEnd) nextExpression=std::min(nextExpression,fadeEnd);
        bool expressionAssigned=false;
        for (size_t i=0;i<curves.size();++i) {
            const auto& settings=config.lfos[i];
            if (!settings.enabled) continue;
            expressionAssigned|=settings.cc==11;
            auto& curve=curves[i];
            const int value=curve.valueAt(clock,settings,config.sync,config.bpm,modulation,
                                          [this](double seconds) { return samples(seconds); });
            if (config.sync) nextExpression=std::min(nextExpression,curve.retarget);
            const int output=settings.cc==11 ? keys_assist::fadedExpression(value,clock,fadeEnd) : value;
            if (output!=curve.last) {
                emitCC(settings.cc,output,at,emit);
                curve.last=output;
            }
        }
        if (expressionAssigned) {
            standaloneExpression=-1;
        } else if (clock<=fadeEnd && fadeEnd>0) {
            const int output=keys_assist::fadedExpression(127,clock,fadeEnd);
            if (output!=standaloneExpression) emitCC(11,output,at,emit);
            standaloneExpression=output;
        }
    }
};
}
