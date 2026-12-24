// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static AudioFrame eventFrame(int id,bool follows=false) {
    AudioFrame frame;frame.active=frame.listenerValid=frame.headphoneMode=true;
    frame.volume=frame.musicVolume=1;
    frame.sources[2]={{100,0,0},7,true};
    VehicleSoundEvents events;events.emit({id,7,.25f,1,false,follows,10,500},{100,0,0});
    appendVehicleSounds(frame.events,events,frame.listener,true,2,7);
    return frame;
}
int main(){try{
    EngineSoundBank bank;
    auto impulse=std::make_shared<PcmSound>();impulse->channels=1;impulse->sampleRate=48000;impulse->samples={1};
    auto padded=std::make_shared<PcmSound>(*impulse);padded->samples.resize(640,0);
    auto noise=std::make_shared<PcmSound>();noise->channels=1;noise->sampleRate=48000;
    uint32_t seed=19;for(unsigned n=0;n<144000;++n){seed=seed*1664525u+1013904223u;noise->samples.push_back((int(seed>>16)-32768)*(.15f/32768));}
    bank.sounds[52]=impulse;bank.sounds[53]=padded;bank.sounds[54]=noise;bank.sounds[143]=noise;
    {
        auto shortMixer=std::make_unique<AudioMixer>(bank,48000),longMixer=std::make_unique<AudioMixer>(bank,48000);
        AudioFrame warm;warm.active=true;warm.volume=1;shortMixer->submit(warm);longMixer->submit(warm);
        std::array<float,2048> a{},b{};
        for(unsigned i=0;i<10;++i){shortMixer->render(a.data(),1024);longMixer->render(b.data(),1024);}
        shortMixer->submit(eventFrame(52));longMixer->submit(eventFrame(53));
        shortMixer->render(a.data(),1024);longMixer->render(b.data(),1024);
        double tail=0;for(unsigned n=0;n<a.size();++n){require(std::abs(a[n]-b[n])<1e-8f,"One-frame clip lost its measured FIR tail");if(n>2)tail+=a[n]*a[n];}
        require(tail>1e-15&&shortMixer->activeVoices()==0&&longMixer->activeVoices()==0,"FIR tail silent or voice failed to retire");
    }
    std::array<float,512> a{},b{};
    auto energy=[&](AudioMixer &mixer,AudioFrame &frame,unsigned blocks) {
        std::array<double,2> e{};
        for(unsigned block=0;block<blocks;++block){mixer.submit(frame);mixer.render(a.data(),256);frame.events={};
            if(block+20>=blocks)for(unsigned n=0;n<256;++n)for(unsigned ear=0;ear<2;++ear)e[ear]+=a[n*2+ear]*a[n*2+ear];}
        return e;
    };
    {
        auto mixer=std::make_unique<AudioMixer>(bank,48000);auto frame=eventFrame(54);
        require(frame.events.sounds[0].worldPositioned&&frame.events.sounds[0].followingSource==-1,"Fixed explosion inherited a vehicle owner");
        auto e=energy(*mixer,frame,40);require(e[1]>2*e[0],"World one-shot not on right");
        frame.listener.forward={0,-1,0};e=energy(*mixer,frame,40);
        require(e[0]>2*e[1]&&mixer->activeVoices()==1,"Head turn failed to reproject existing one-shot");
        frame.sources[2].position={-100,0,0};e=energy(*mixer,frame,40);
        require(e[0]>2*e[1],"Fixed explosion moved with unrelated racer snapshot");
        frame.menuContext=true;mixer->submit(frame);mixer->render(a.data(),256);
        for(float value:a)require(value==0,"Paused menu retained positional filter history");
    }
    {
        auto mixer=std::make_unique<AudioMixer>(bank,48000);auto frame=eventFrame(54);
        auto near=energy(*mixer,frame,40);frame.listener.position={-300,0,0};auto far=energy(*mixer,frame,40);
        require(far[1]>0&&far[1]<near[1]*.15,"Existing one-shot did not retain original distance rolloff");
        frame.headphoneMode=false;frame.listener.position={};frame.listener.forward={0,-1,0};auto turned=energy(*mixer,frame,60);
        require(turned[0]>2*turned[1],"Stereo fallback did not follow head orientation");
    }
    {
        auto mixer=std::make_unique<AudioMixer>(bank,48000);auto frame=eventFrame(54,true);
        require(frame.events.sounds[0].followingSource==2,"Original following-source flag was discarded");
        energy(*mixer,frame,40);frame.sources[2].position={-100,0,0};auto e=energy(*mixer,frame,40);
        require(e[0]>2*e[1]&&mixer->activeVoices()==1,"Following speech/boost did not move without retriggering");
        ++frame.sources[2].generation;energy(*mixer,frame,100);
        require(mixer->activeVoices()==0,"Recovery generation rebound old cue to new vehicle pose");
    }
    {
        auto mixer=std::make_unique<AudioMixer>(bank,48000),dry=std::make_unique<AudioMixer>(bank,48000);
        auto frame=eventFrame(54),plain=frame;plain.headphoneMode=false;
        for(unsigned block=0;block<40;++block){mixer->submit(frame);dry->submit(plain);mixer->render(a.data(),256);dry->render(b.data(),256);frame.events={};plain.events={};}
        frame.listenerValid=false;
        for(unsigned block=0;block<100;++block){mixer->submit(frame);dry->submit(plain);mixer->render(a.data(),256);dry->render(b.data(),256);}
        for(unsigned n=0;n<a.size();++n)require(std::abs(a[n]-b[n])<1e-6f,"Missing tracking did not return to stereo without restarting clip");
        frame.listenerValid=true;frame.listener.forward={NAN,0,0};
        for(unsigned block=0;block<10;++block){mixer->submit(frame);mixer->render(a.data(),256);for(float value:a)require(std::isfinite(value),"Invalid head pose poisoned PCM");}
        frame.listener.forward={0,1,0};auto e=energy(*mixer,frame,40);require(e[1]>2*e[0],"Tracking recovery failed to restore existing positional voice");
    }
    {
        auto mixer=std::make_unique<AudioMixer>(bank,48000),dry=std::make_unique<AudioMixer>(bank,48000);
        auto frame=eventFrame(143);frame.events.sounds[0].headphones=true;frame.events.sounds[0].worldPositioned=true;
        auto plain=frame;plain.events.sounds[0].headphones=false;plain.events.sounds[0].worldPositioned=false;
        for(unsigned block=0;block<10;++block){mixer->submit(frame);dry->submit(plain);mixer->render(a.data(),256);dry->render(b.data(),256);require(a==b,"Music was spatialized by malformed positional metadata");frame.events={};plain.events={};}
    }
    EngineSoundBank stressBank;AudioFrame stress;stress.active=stress.listenerValid=stress.headphoneMode=true;stress.volume=.3f;
    for(unsigned slot=0;slot<16;++slot){stressBank.sounds[52+slot]=noise;OriginalSoundRequest request{int(52+slot),7,.25f,.025f,true};request.worldPositioned=true;request.sourcePosition={std::sin(slot*.392699f)*100,std::cos(slot*.392699f)*100,slot*2.f};request.sourceVolume=.025f;request.minDistance=10;request.maxDistance=5000;stress.events.emit(request);}
    auto mixer=std::make_unique<AudioMixer>(stressBank,48000);std::array<double,1000> timing{};
    for(unsigned block=0;block<timing.size();++block){stress.listener.forward={std::sin(block*.003f),std::cos(block*.003f),0};const auto start=std::chrono::steady_clock::now();mixer->submit(stress);mixer->render(a.data(),256);timing[block]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}
    std::sort(timing.begin(),timing.end());require(mixer->activeVoices()==16&&timing[950]<256./48000*1000,"Sixteen moving filters exceed callback block budget");
    auto stopped=stress;stopped.events={};
    for(unsigned block=0;block<100;++block){mixer->submit(stopped);mixer->render(a.data(),256);}
    require(mixer->activeVoices()==0,"Distance reprojection kept unrequested positioned loops alive");
    std::cout<<"PASS fixed/following world one-shots,live head turns without retrigger,distance rolloff/stereo reprojection,source generation retirement,full FIR tails,tracking loss/return,menu silence,music isolation;16 binaural voices with moving head submit+256frame render p95="<<timing[950]<<"ms max="<<timing.back()<<"ms;no live AAudio/OpenXR claim\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
