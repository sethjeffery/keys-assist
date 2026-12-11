// SPDX-License-Identifier: AGPL-3.0-only
#include <AudioToolbox/AudioToolbox.h>
#include <CoreMIDI/CoreMIDI.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
static double hostSample=0;
static bool hostPlaying=true;
static int ons=0, offs=0, cc=0, modulationCC=0, transportCalls=0;
static void checked(OSStatus s, int line) { if (s) { std::fprintf(stderr,"AU error %d at line %d\n",(int)s,line); std::exit(1); } }
#define check(s) checked((s), __LINE__)
static OSStatus output(void*, const AudioTimeStamp*, UInt32, const MIDIPacketList* list) {
    auto* p=&list->packet[0];
    for (UInt32 i=0;i<list->numPackets;++i,p=MIDIPacketNext(p)) {
        for (int j=0;j+2<p->length;j+=3) {
            auto status=p->data[j]&0xf0;
            if (status==0x90 && p->data[j+2]) ++ons;
            if (status==0x80 || (status==0x90 && !p->data[j+2])) ++offs;
            if (status==0xb0 && p->data[j+1]==11) ++cc;
            if (status==0xb0 && p->data[j+1]==1) ++modulationCC;
        }
    }
    return noErr;
}
static OSStatus transport(void*, Boolean* playing, Boolean* changed, Float64* sample, Boolean* cycle, Float64* start, Float64* end) {
    ++transportCalls; *playing=hostPlaying; *changed=false; *sample=hostSample; *cycle=false; *start=0; *end=0; return noErr;
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto url=CFURLCreateFromFileSystemRepresentation(nullptr,(const UInt8*)argv[1],(CFIndex)std::strlen(argv[1]),true);
    auto bundle=CFBundleCreate(nullptr,url); CFRelease(url);
    if (!bundle || !CFBundleLoadExecutable(bundle)) return 3;
#if MODULATION_ONLY
    const auto factoryName=CFSTR("GenerativeModulationAUFactory");
    const auto pluginName=CFSTR("Keys Assist: Modulator");
    AudioComponentDescription desc{'aumi','GnMd','PdPl',0,0};
#else
    const auto factoryName=CFSTR("Pad_Player_v2AUFactory");
    const auto pluginName=CFSTR("Keys Assist: Generative Pad");
    AudioComponentDescription desc{'aumi','PdV2','PdPl',0,0};
#endif
    auto factory=(AudioComponentFactoryFunction)CFBundleGetFunctionPointerForName(bundle,factoryName);
    if (!factory) { std::puts("Missing factory"); return 4; }
    auto component=AudioComponentRegister(&desc,pluginName,0x20000,factory);
    AudioUnit unit{}; check(AudioComponentInstanceNew(component,&unit));
    #if !MODULATION_ONLY
    CFArrayRef presets=nullptr;
    UInt32 size=sizeof(presets);
    check(AudioUnitGetProperty(unit,kAudioUnitProperty_FactoryPresets,kAudioUnitScope_Global,0,&presets,&size));
    constexpr const char* names[]={"Silent","Drone","Drone Low","Drone 1+5","Texture","Texture Thick","Melody","Sprinkle",
        "Texture (minor)","Texture Thick (minor)","Melody (minor)","Sprinkle (minor)"};
    if (!presets || CFArrayGetCount(presets)!=sizeof(names)/sizeof(names[0])) return 5;
    for (CFIndex i=0;i<CFArrayGetCount(presets);++i) {
        auto* preset=static_cast<const AUPreset*>(CFArrayGetValueAtIndex(presets,i));
        char name[64]{};
        if (preset->presetNumber!=i || !CFStringGetCString(preset->presetName,name,sizeof(name),kCFStringEncodingUTF8)
            || std::strcmp(name,names[i])!=0) return 6;
    }
    const auto drone=*static_cast<const AUPreset*>(CFArrayGetValueAtIndex(presets,1));
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_PresentPreset,kAudioUnitScope_Global,0,&drone,sizeof(drone)));
    CFRelease(presets);
    #endif
    UInt32 parameterBytes=0;
    check(AudioUnitGetPropertyInfo(unit,kAudioUnitProperty_ParameterList,kAudioUnitScope_Global,0,&parameterBytes,nullptr));
    std::vector<AudioUnitParameterID> parameters(parameterBytes/sizeof(AudioUnitParameterID));
    check(AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterList,kAudioUnitScope_Global,0,parameters.data(),&parameterBytes));
    int configured=0;
    for (auto id:parameters) {
        AudioUnitParameterInfo info{}; UInt32 infoSize=sizeof(info);
        check(AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterInfo,kAudioUnitScope_Global,id,&info,&infoSize));
        if (info.cfNameString && CFEqual(info.cfNameString,CFSTR("Modulator 2 Enabled"))) {
            check(AudioUnitSetParameter(unit,id,kAudioUnitScope_Global,0,1,0));
            ++configured;
        }
        if (info.cfNameString && CFEqual(info.cfNameString,CFSTR("Fade In"))) {
            check(AudioUnitSetParameter(unit,id,kAudioUnitScope_Global,0,.4f/60.f,0));
            ++configured;
        }
        if (info.flags&kAudioUnitParameterFlag_CFNameRelease) CFRelease(info.cfNameString);
    }
    if (configured!=(MODULATION_ONLY ? 0 : 2)) return 7;
    AUMIDIOutputCallbackStruct cb{output,nullptr};
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_MIDIOutputCallback,kAudioUnitScope_Global,0,&cb,sizeof(cb)));
    HostCallbackInfo host{}; host.transportStateProc=transport;
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_HostCallbacks,kAudioUnitScope_Global,0,&host,sizeof(host)));
    Float64 rate=44100;
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_SampleRate,kAudioUnitScope_Output,0,&rate,sizeof(rate)));
    check(AudioUnitInitialize(unit));
    float data[2][512]{};
    struct { UInt32 count; AudioBuffer buffers[2]; } storage{2,{{1,sizeof(data[0]),data[0]},{1,sizeof(data[1]),data[1]}}};
    for (int i=0;i<8000;++i) {
        hostSample=i*512; hostPlaying=i<7000;
        AudioTimeStamp ts{}; ts.mSampleTime=hostSample; ts.mFlags=kAudioTimeStampSampleTimeValid;
        AudioUnitRenderActionFlags flags=0;
        check(AudioUnitRender(unit,&flags,&ts,0,512,(AudioBufferList*)&storage));
    }
    check(AudioUnitUninitialize(unit)); check(AudioComponentInstanceDispose(unit));
    std::printf("AU probe: generated note-ons=%d note-offs=%d CC11=%d transport queries=%d\n",ons,offs,cc,transportCalls);
    return ons==(MODULATION_ONLY ? 0 : 1) && ons==offs && (MODULATION_ONLY ? cc==0 && modulationCC>1 : cc>1) && transportCalls>0 ? 0:1;
}
