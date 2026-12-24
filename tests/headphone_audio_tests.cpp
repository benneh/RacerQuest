// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "spatial_audio.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace rq;
static void require(bool value,const char *why){if(!value)throw std::runtime_error(why);}
static Vec3 direction(float azimuth,float elevation){const float a=azimuth*.017453292519943f,e=elevation*.017453292519943f;return {std::sin(a)*std::cos(e),std::sin(e),std::cos(a)*std::cos(e)};}
int main(int argc,char **argv){try{
    require(argc==2,"headphone_audio_tests independent publisher PCM fixture");
    HeadphoneBank measured(44100);
    std::ifstream input(argv[1],std::ios::binary);uint32_t count=0;input.read(reinterpret_cast<char*>(&count),4);
    require(count==368,"Incomplete independent publisher fixture");
    float maximum=0;
    for(unsigned i=0;i<count;++i){
        float angles[2];HeadphoneFilters expected{},actual{};
        input.read(reinterpret_cast<char*>(angles),8);
        for(auto &ear:expected)input.read(reinterpret_cast<char*>(ear.data()),128*4);
        require(bool(input),"Truncated measurement fixture");
        require(measured.filters(direction(angles[0],angles[1]),actual),"Measured direction rejected");
        for(unsigned ear=0;ear<2;++ear)for(unsigned n=0;n<128;++n)maximum=std::max(maximum,std::abs(expected[ear][n]-actual[ear][n]));
    }
    require(maximum<.00005f,"Native FIR differs from independently decoded measured PCM");
    for(unsigned rate:{8000u,32000u,44100u,48000u,96000u,192000u}){
        HeadphoneBank bank(rate);HeadphoneFilters right{},left{},front{},rear{},high{},low{};
        require(bank.filters({1,0,0},right)&&bank.filters({-1,0,0},left),"Side filters missing");
        bank.filters({0,0,1},front);bank.filters({0,0,-1},rear);bank.filters({0,1,0},high);bank.filters({0,-1,0},low);
        unsigned peak[2]{};double energy[2]{},difference=0,elevationDifference=0;
        for(unsigned ear=0;ear<2;++ear)for(unsigned n=0;n<bank.taps();++n){
            require(std::isfinite(right[ear][n])&&std::abs(right[ear][n]-left[1-ear][n])<1e-6f,"Ear mirror mismatch");
            energy[ear]+=right[ear][n]*right[ear][n];
            if(std::abs(right[ear][n])>std::abs(right[ear][peak[ear]]))peak[ear]=n;
            difference+=std::abs(front[ear][n]-rear[ear][n]);
            elevationDifference+=std::abs(high[ear][n]-low[ear][n]);
        }
        require(energy[1]>energy[0]*2&&peak[1]<peak[0],"Right source lacks near-ear gain/arrival lead");
        require(difference>.1&&elevationDifference>.1,"Front/back/elevation cues disappeared");
        require(!bank.filters({},front)&&!bank.filters({INFINITY,0,0},front),"Invalid direction accepted");
        HeadphoneVoice voice;voice.aim(bank,{1,0,0},true);
        for(unsigned n=0;n<rate/2;++n)voice.process(0,0,{1,1});
        for(unsigned n=0;n<bank.taps();++n){auto value=voice.process(n?0:1,n?0:1,{1,1});for(unsigned ear=0;ear<2;++ear){if(std::abs(value[ear]-right[ear][n])>=.00001f)std::cerr<<"Impulse mismatch rate="<<rate<<" tap="<<n<<" ear="<<ear<<" actual="<<value[ear]<<" expected="<<right[ear][n]<<'\n';require(std::abs(value[ear]-right[ear][n])<.00001f,"Streaming impulse differs from FIR");}}
        voice.aim(bank,{},false);for(unsigned n=0;n<rate/2;++n)voice.process(0,0,{1,1});
        require(voice.process(.3f,-.2f,{.7f,1})==std::array<float,2>{.3f*.7f,-.2f},"Disabled filter changed stereo or retained tail");
    }
    OriginalSoundRequest request{166,4,.25f,1,true};AudioListener listener;
    applyRivalHeadphones(request,{10,0,0},listener,true);require(request.headphones&&request.headDirection.x==1,"Head-space right mapping failed");
    listener.forward={1,0,0};applyRivalHeadphones(request,{10,0,0},listener,true);require(request.headphones&&request.headDirection.z==1,"Head rotation did not move source to front");
    request.sound=170;applyRivalHeadphones(request,{10,0,0},listener,true);require(!request.headphones,"Local engine entered rival filter");
    EngineSoundBank sounds;auto pcm=std::make_shared<PcmSound>();pcm->channels=1;pcm->sampleRate=48000;
    uint32_t random=17;for(unsigned i=0;i<48000;++i){random=random*1664525u+1013904223u;pcm->samples.push_back((int(random>>16)-32768)*(.15f/32768));}
    for(unsigned id:{143u,166u,167u,168u,169u,170u,171u,172u,173u,174u,175u,176u,177u,178u,179u,180u})sounds.sounds[id]=pcm;
    auto mixer=std::make_unique<AudioMixer>(sounds,48000),dry=std::make_unique<AudioMixer>(sounds,48000);
    AudioFrame frame;frame.active=true;frame.volume=1;frame.musicVolume=1;request={166,4,.25f,.8f,true};request.pan=.5f;request.headphones=true;request.headDirection={1,0,0};frame.events.emit(request);
    AudioFrame plain=frame;plain.events.sounds[0].headphones=false;
    std::array<float,512> a{},b{};
    double energy[2]{};
    for(unsigned block=0;block<200;++block){mixer->submit(frame);dry->submit(plain);mixer->render(a.data(),256);dry->render(b.data(),256);if(block>100)for(unsigned n=0;n<256;++n){energy[0]+=a[n*2]*a[n*2];energy[1]+=a[n*2+1]*a[n*2+1];}}
    require(energy[1]>energy[0]*2,"Actual mixer has reversed/absent binaural gain");
    frame=plain;
    for(unsigned block=0;block<100;++block){mixer->submit(frame);dry->submit(plain);mixer->render(a.data(),256);dry->render(b.data(),256);}
    for(unsigned n=0;n<a.size();++n)require(std::abs(a[n]-b[n])<1e-6f,"Stereo toggle did not restore original mixer output");
    frame.menuContext=true;frame.events={};mixer->submit(frame);mixer->render(a.data(),256);for(float v:a)require(v==0,"Menu transition leaked headphone history");
    // Sixteen actual mixer voices, including the two original rival loop IDs.
    frame={};frame.active=true;frame.volume=.2f;frame.musicVolume=.2f;
    for(unsigned id:{143u,166u,167u,168u,169u,170u,171u,172u,173u,174u,175u,176u,177u,178u,179u,180u}){OriginalSoundRequest r{int(id),4,.25f,.1f,true};r.headphones=id==166||id==167;r.headDirection=id==166?Vec3{1,0,0}:Vec3{-1,0,0};frame.events.emit(r);}
    std::array<double,1000> times{};
    for(unsigned block=0;block<times.size();++block){const auto start=std::chrono::steady_clock::now();mixer->submit(frame);mixer->render(a.data(),256);times[block]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}
    std::sort(times.begin(),times.end());require(times[950]<256./48000*1000,"Audio producer+render p95 exceeds callback block duration");
    std::cout<<"PASS 368 publisher FIRs max error="<<maximum<<";six sample rates,ear timing/gain,front/back/elevation,streaming impulse,head rotation,stereo toggle,menu history;16voice submit+256frame render p95="<<times[950]<<"ms max="<<times.back()<<"ms (no AAudio/OpenXR or comfort claim)\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
