// SPDX-License-Identifier: AGPL-3.0-or-later
#include "spatial_doppler.hpp"
#include "audio_mixer.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
float frequency(float ratio,int id=166,bool loop=true){
    EngineSoundBank bank;auto pcm=std::make_shared<PcmSound>();pcm->sampleRate=48000;pcm->channels=1;
    for(unsigned i=0;i<48000;++i)pcm->samples.push_back(.4f*std::sin(2*3.141592653589793*440*i/48000));bank.sounds[id]=pcm;
    AudioMixer mixer(bank,48000);AudioFrame frame;frame.active=true;frame.volume=frame.musicVolume=1;frame.events.emit({id,4,.25f,1,loop});
    applyRivalDoppler(frame.events.sounds[0],ratio);std::array<float,960> samples{};unsigned crossings=0;float previous=0;
    for(unsigned block=0;block<120;++block){mixer.submit(frame);mixer.render(samples.data(),480);
        for(unsigned i=0;i<480;++i){const float x=samples[i*2];require(std::isfinite(x)&&std::abs(x)<=1,"Invalid mixed PCM");if(block>=20&&previous<=0&&x>0)++crossings;previous=x;}}
    return float(crossings); // last100blocks = one measured second
}
int main(){try{
    const float c=audioSoundSpeed;
    const float approach=nativeDopplerRatio({100,0,0},{},{-100,0,0},{});
    const float recede=nativeDopplerRatio({100,0,0},{},{100,0,0},{});
    require(std::abs(approach-c/(c-100))<1e-6f&&std::abs(recede-c/(c+100))<1e-6f,"Acoustic radial ratio differs");
    require(nativeDopplerRatio({100,0,0},{},{100,0,0},{100,0,0})==1,"Equal motion changed pitch");
    require(nativeDopplerRatio({}, {},{1e9f,0,0},{})==1,"Coincident sources produced singular pitch");
    require(nativeDopplerRatio({100,0,0},{},{-1e9f,0,0},{})<=2,"Sonic case escaped safe ratio");
    RivalDopplerScene scene;
    require(scene.begin({},.01,0)&&scene.source(0,{101,0,0},.01,0,true)==1,"First source frame shifted pitch");
    scene.begin({},.01,0);const auto live=scene.source(0,{100,0,0},.01,0,true);require(live>1,"Approaching rival did not shift pitch");
    require(scene.source(1,{100,0,0},.01,0,true)==1,"Another source inherited motion");
    scene.begin({},.01,0);require(scene.source(0,{99,0,0},.01,1,true)==1,"Recovery generation created pitch burst");
    scene.begin({},.01,0);require(scene.source(0,{98,0,0},.01,1,true,true)==1,"Active recovery did not hold unity pitch");
    scene.begin({10000,0,0},.01,0);require(scene.source(0,{97,0,0},.01,1,true)==1,"Listener teleport created pitch burst");
    scene.begin({10000,0,0},.01,0);require(scene.source(0,{-10000,0,0},.01,1,true)==1,"Source teleport created pitch burst");
    scene.reset();scene.begin({},.01,0);require(scene.source(0,{100,0,0},.01,0,true)==1,"Pause/reset retained motion");
    scene.begin({},.01,0);scene.source(0,{99,0,0},.01,0,false);scene.begin({},.01,0);require(scene.source(0,{98,0,0},.01,0,true)==1,"Reappearing source retained stale motion");
    require(!scene.begin({},0,0)&&scene.source(99,{},.01,0,true)==1,"Invalid state escaped bounds guard");
    const auto flat=frequency(1),up=frequency(approach),down=frequency(recede),local=frequency(approach,170),music=frequency(approach,143);
    require(std::abs(flat-440)<=1&&std::abs(up-440*approach)<=2&&std::abs(down-440*recede)<=2,"Actual mixer PCM pitch differs");
    require(std::abs(local-440)<=1&&std::abs(music-440)<=1,"Doppler changed local engine or music");
    OriginalSoundRequest oneShot{166,4,.25f,1,false};applyRivalDoppler(oneShot,approach);require(oneShot.pitch==.25f,"Nonloop sound shifted");
    std::array<double,4096> timings{};scene.reset();
    for(unsigned f=0;f<timings.size();++f){const auto start=std::chrono::steady_clock::now();const float x=float(f)/120*100;scene.begin({x,0,0},1./120,0);
        for(unsigned slot=0;slot<12;++slot)scene.source(slot,{x+100+slot*20.f,slot*10.f,0},1./120,0,true);
        timings[f]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}
    std::sort(timings.begin(),timings.end());
    std::cout<<"PASS rival Doppler PCM:unity="<<flat<<"Hz approach="<<up<<"Hz recede="<<down<<"Hz local="<<local<<"Hz music="<<music<<"Hz;history/reset/teleport/tracking gates;12source producer p95="<<timings[3891]<<"ms max="<<timings.back()<<"ms\n";return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
