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
static int ons=0, offs=0, cc=0, transportCalls=0,inputOns=0,inputOffs=0;
static int sectionNameUpdates=0;
static void checked(OSStatus s, int line) { if (s) { std::fprintf(stderr,"AU error %d at line %d\n",(int)s,line); std::exit(1); } }
#define check(s) checked((s), __LINE__)
static OSStatus output(void*, const AudioTimeStamp*, UInt32, const MIDIPacketList* list) {
    auto* p=&list->packet[0];
    for (UInt32 i=0;i<list->numPackets;++i,p=MIDIPacketNext(p)) {
        for (int j=0;j+2<p->length;j+=3) {
            auto status=p->data[j]&0xf0;
            const bool on=status==0x90 && p->data[j+2];
            const bool off=status==0x80 || (status==0x90 && !p->data[j+2]);
            if((p->data[j]&0x0f)==0){if(on)++ons;if(off)++offs;}
            if((p->data[j]&0x0f)==1 && p->data[j+1]==75){if(on)++inputOns;if(off)++inputOffs;}
            if (status==0xb0 && p->data[j+1]==11) ++cc;
        }
    }
    return noErr;
}
static OSStatus transport(void*, Boolean* playing, Boolean* changed, Float64* sample, Boolean* cycle, Float64* start, Float64* end) {
    ++transportCalls; *playing=hostPlaying; *changed=false; *sample=hostSample; *cycle=false; *start=0; *end=0; return noErr;
}
int main(int argc,char** argv) {
    if (argc!=3) return 2;
    auto url=CFURLCreateFromFileSystemRepresentation(nullptr,(const UInt8*)argv[1],(CFIndex)std::strlen(argv[1]),true);
    auto bundle=CFBundleCreate(nullptr,url); CFRelease(url);
    if (!bundle || !CFBundleLoadExecutable(bundle)) return 3;
    auto factory=(AudioComponentFactoryFunction)CFBundleGetFunctionPointerForName(bundle,CFSTR("ArrangerAUFactory"));
    if (!factory) { std::puts("Missing factory"); return 4; }
    AudioComponentDescription desc{'aumi','Arng','PdPl',0,0};
    auto component=AudioComponentRegister(&desc,CFSTR("Keys Assist: Arranger"),0x20000,factory);
    AudioUnit unit{}; check(AudioComponentInstanceNew(component,&unit));
    UInt32 parameterBytes=0;Boolean writable=false;
    check(AudioUnitGetPropertyInfo(unit,kAudioUnitProperty_ParameterList,kAudioUnitScope_Global,0,&parameterBytes,&writable));
    std::vector<AudioUnitParameterID> parameters(parameterBytes/sizeof(AudioUnitParameterID));
    check(AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterList,kAudioUnitScope_Global,0,parameters.data(),&parameterBytes));
    if(parameters.size()!=27)return 7;
    AudioUnitParameterID selectSecond=0,activeSecond=0,activeFirst=0,currentSection=0,passNotes=0;int selects=0,actives=0;
    bool foundPassNotes=false;
    for(auto id:parameters){
        AudioUnitParameterInfo info{};UInt32 infoSize=sizeof(info);
        check(AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterInfo,kAudioUnitScope_Global,id,&info,&infoSize));
        char name[128]{};if(info.cfNameString)CFStringGetCString(info.cfNameString,name,sizeof(name),kCFStringEncodingUTF8);
        if(std::strstr(name," Select")){++selects;if(!(info.flags&kAudioUnitParameterFlag_IsWritable))return 8;}
        if(std::strstr(name," Active")){++actives;if((info.flags&kAudioUnitParameterFlag_IsWritable) || !(info.flags&kAudioUnitParameterFlag_IsReadable))return 9;}
        if(std::strcmp(name,"Section 2 Select")==0)selectSecond=id;
        if(std::strcmp(name,"Section 2 Active")==0)activeSecond=id;
        if(std::strcmp(name,"Section 1 Active")==0)activeFirst=id;
        if(std::strcmp(name,"Pass MIDI Notes")==0) {
            if(info.defaultValue!=0 || !(info.flags&kAudioUnitParameterFlag_IsWritable))return 19;
            passNotes=id;
            foundPassNotes=true;
        }
        if(std::strcmp(name,"Current Section")==0) {
            if(!(info.flags&kAudioUnitParameterFlag_IsWritable) || !(info.flags&kAudioUnitParameterFlag_IsReadable))return 13;
            if(info.unit!=kAudioUnitParameterUnit_Indexed || info.minValue!=0 || info.maxValue!=11 || info.defaultValue!=4
                || (info.flags&kAudioUnitParameterFlag_NonRealTime)
                || !(info.flags&kAudioUnitParameterFlag_ValuesHaveStrings))return 15;
            currentSection=id;
        }
        if(info.flags&kAudioUnitParameterFlag_CFNameRelease)CFRelease(info.cfNameString);
    }
    if(selects!=8 || actives!=8)return 10;
    if(!foundPassNotes)return 19;
    auto checkNames=[&](CFStringRef second) {
        CFArrayRef names=nullptr;
        UInt32 bytes=sizeof(names);
        check(AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterValueStrings,kAudioUnitScope_Global,currentSection,&names,&bytes));
        if (!names || CFArrayGetCount(names)!=12 || !CFEqual(CFArrayGetValueAtIndex(names,3),CFSTR("Verse 1"))
            || !CFEqual(CFArrayGetValueAtIndex(names,4),CFSTR("Verse 1"))
            || !CFEqual(CFArrayGetValueAtIndex(names,5),second)) std::exit(16);
        CFRelease(names);
    };
    checkNames(CFSTR("Verse 2"));
    check(AudioUnitAddPropertyListener(unit,kAudioUnitProperty_ParameterValueStrings,
        [](void*,AudioUnit,AudioUnitPropertyID,AudioUnitScope,AudioUnitElement) { ++sectionNameUpdates; },nullptr));
    CFPropertyListRef state{};UInt32 size=sizeof(state);
    check(AudioUnitGetProperty(unit,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&state,&size));
    auto dictionary=CFDictionaryCreateMutableCopy(nullptr,0,(CFDictionaryRef)state);CFRelease(state);
    auto* file=std::fopen(argv[2],"rb");if(!file)return 5;std::fseek(file,0,SEEK_END);auto bytes=std::ftell(file);std::rewind(file);
    std::vector<UInt8> storageBytes((size_t)bytes);if(std::fread(storageBytes.data(),1,(size_t)bytes,file)!=(size_t)bytes)return 6;std::fclose(file);
    auto stateData=CFDataCreate(nullptr,storageBytes.data(),bytes);CFDictionarySetValue(dictionary,CFSTR("jucePluginState"),stateData);CFRelease(stateData);
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&dictionary,sizeof(dictionary)));CFRelease(dictionary);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode,.05,false);
    checkNames(CFSTR("Bridge"));
    if(sectionNameUpdates==0)return 17;
    AUMIDIOutputCallbackStruct cb{output,nullptr};
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_MIDIOutputCallback,kAudioUnitScope_Global,0,&cb,sizeof(cb)));
    HostCallbackInfo host{}; host.transportStateProc=transport;
    host.beatAndTempoProc=[](void*,Float64* beat,Float64* tempo)->OSStatus{if(beat)*beat=hostSample*2/44100;if(tempo)*tempo=120;return noErr;};
    host.musicalTimeLocationProc=[](void*,UInt32* offset,Float32* num,UInt32* den,Float64* downbeat)->OSStatus{if(offset)*offset=0;if(num)*num=4;if(den)*den=4;if(downbeat)*downbeat=0;return noErr;};
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_HostCallbacks,kAudioUnitScope_Global,0,&host,sizeof(host)));
    Float64 rate=44100;
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_SampleRate,kAudioUnitScope_Output,0,&rate,sizeof(rate)));
    check(AudioUnitInitialize(unit));
    float data[2][512]{};
    struct { UInt32 count; AudioBuffer buffers[2]; } storage{2,{{1,sizeof(data[0]),data[0]},{1,sizeof(data[1]),data[1]}}};
    auto render=[&]{
        AudioTimeStamp ts{};ts.mSampleTime=hostSample;ts.mFlags=kAudioTimeStampSampleTimeValid;
        AudioUnitRenderActionFlags flags=0;
        check(AudioUnitRender(unit,&flags,&ts,0,512,(AudioBufferList*)&storage));
    };
    for (int i=0;i<8000;++i) {
        hostSample=i*512; hostPlaying=i<7000;
        if(i==7001)check(MusicDeviceMIDIEvent(unit,0x91,75,100,27));
        if(i==7002)check(MusicDeviceMIDIEvent(unit,0x81,75,0,31));
        render();
    }
    if(inputOns!=0 || inputOffs!=0)return 20;
    check(AudioUnitSetParameter(unit,passNotes,kAudioUnitScope_Global,0,1,0));
    hostSample+=512;
    check(MusicDeviceMIDIEvent(unit,0x91,75,100,27));
    render();
    hostSample+=512;
    check(MusicDeviceMIDIEvent(unit,0x81,75,0,31));
    render();
    check(AudioUnitSetParameter(unit,currentSection,kAudioUnitScope_Global,0,5,0));
    hostSample+=512;render();
    AudioUnitParameterValue selected=0,active=0,previous=0;
    check(AudioUnitGetParameter(unit,selectSecond,kAudioUnitScope_Global,0,&selected));
    check(AudioUnitGetParameter(unit,activeSecond,kAudioUnitScope_Global,0,&active));
    if(selected!=1 || active!=0)return 11;
    hostPlaying=true;hostSample+=512;render();
    check(AudioUnitGetParameter(unit,activeSecond,kAudioUnitScope_Global,0,&active));
    check(AudioUnitGetParameter(unit,activeFirst,kAudioUnitScope_Global,0,&previous));
    if(active!=1 || previous!=0)return 12;
    AudioUnitParameterValue current=0;
    check(AudioUnitGetParameter(unit,currentSection,kAudioUnitScope_Global,0,&current));
    if(current!=5)return 18;
    auto checkText=[&](const AudioUnitParameterValue* value,CFStringRef expected) {
        AudioUnitParameterStringFromValue sectionText{currentSection,value,nullptr};
        UInt32 textSize=sizeof(sectionText);
        check(AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterStringFromValue,kAudioUnitScope_Global,0,&sectionText,&textSize));
        if(!sectionText.outString || !CFEqual(sectionText.outString,expected))std::exit(14);
        CFRelease(sectionText.outString);
    };
    checkText(&current,CFSTR("Bridge"));
    checkText(nullptr,CFSTR("Bridge"));
    hostPlaying=false;hostSample+=512;render();
    checkText(nullptr,CFSTR("Bridge"));
    std::printf("AU mapping: %zu parameters, %d selection controls, %d read-only active indicators; host selection/feedback passed\n",parameters.size(),selects,actives);
    check(AudioUnitUninitialize(unit)); check(AudioComponentInstanceDispose(unit));
    std::printf("Arranger AU probe: generated note-ons=%d note-offs=%d CC11=%d transport queries=%d stopped MIDI input=%d/%d\n",ons,offs,cc,transportCalls,inputOns,inputOffs);
    return ons>1 && ons==offs && cc>0 && transportCalls>0 && inputOns==1 && inputOffs==1 ? 0:1;
}
