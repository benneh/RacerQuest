// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_playback.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace rq;
using State=CinematicPlayback::State;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static void waitReady(CinematicPlayback &p){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(p.state()==State::Loading && std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if(p.state()==State::Failed)throw std::runtime_error(p.error());
    check(p.state()==State::Ready,"Playback did not prime");
}
static float ramp(uint64_t sample){return float(int(sample%101)-50)*100;}
static void play(const std::string &path,unsigned rate,bool silent){
    CinematicPlayback p(path,rate);
    waitReady(p);
    check(p.info().width==16 && p.info().height==8,"Wrong playback metadata");
    float buffer[514];
    p.render(buffer,257);
    check(p.clockFrames()==0 && std::all_of(buffer,buffer+514,[](float x){return x==0;}),
          "Paused movie advanced or emitted audio");
    p.setVolume(.5f);p.setPlaying(true);
    CinematicPicture picture;
    bool paused=false,sawBlue=false;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
    while(p.state()!=State::Finished && std::chrono::steady_clock::now()<deadline){
        if(p.state()==State::Failed)throw std::runtime_error(p.error());
        p.takePicture(picture);
        const auto before=p.clockFrames();
        p.render(buffer,257);
        const auto after=p.clockFrames(),advanced=after-before;
        check(advanced<=257,"Playback clock advanced past callback");
        for(unsigned i=0;i<257;++i){
            float expected=0;
            if(!silent && i<advanced){
                const auto n=(before+i)*22050;
                const auto at=n/rate;
                if(at<73500){
                    const float a=ramp(at),b=ramp(std::min<uint64_t>(at+1,73499));
                    expected=(a+(b-a)*(float(n%rate)/rate))*.5f/32768.f;
                }
            }
            check(std::abs(buffer[i*2]-expected)<.000001f &&
                  std::abs(buffer[i*2+1]+expected)<.000001f,"Resampled PCM mismatch");
        }
        p.takePicture(picture);
        if(!picture.pixels.empty()){
            const bool blue=p.clockMicroseconds()>=30*66667ull;
            check(picture.index==(blue?30u:0u),"Picture changed at wrong time");
            check(picture.pixels[0]==(blue?0x001f:0xf800),"Wrong decoded picture");
            sawBlue|=blue;
        }
        check(p.bufferedPictures()<=32,"Picture queue exceeded its bound");
        if(!paused && p.clockMicroseconds()>1000000){
            p.setPlaying(false);const auto held=p.clockFrames();
            for(unsigned i=0;i<10;++i){
                p.render(buffer,257);
                check(p.clockFrames()==held && std::all_of(buffer,buffer+514,[](float x){return x==0;}),
                      "Pause did not silence/freeze playback");
            }
            p.setPlaying(true);paused=true;
        }
        if(!advanced)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const auto expectedFrames=(120ull*66667*rate+999999)/1000000;
    check(p.state()==State::Finished && p.clockFrames()==expectedFrames && sawBlue,
          "Movie did not finish at its declared duration");
    p.render(buffer,257);
    check(std::all_of(buffer,buffer+514,[](float x){return x==0;}),"Finished movie emitted audio");
}
int main(int argc,char **argv){
    try{
        check(argc==2,"cinematic_playback_tests fixture-directory");
        const std::string root=argv[1];
        for(unsigned rate:{22050u,44100u,48000u,96000u})play(root+"/ramp.znm",rate,false);
        play(root+"/silent.znm",48000,true);
        {
            CinematicPlayback p(root+"/ramp.znm",48000);waitReady(p);p.setPlaying(true);
            CinematicPicture picture;
            check(p.takePictureAt(picture,0) && picture.index==0,"Missing initial delayed picture");
            float buffer[512];
            for(unsigned i=0;i<1000 && p.clockMicroseconds()<2050000;++i){
                p.render(buffer,256);
                if(p.underruns())std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            check(p.clockMicroseconds()>=2050000,"Delayed picture fixture did not advance");
            check(!p.takePictureAt(picture,1999999) && picture.index==0,
                  "Submitted audio selected picture ahead of presentation");
            check(p.takePictureAt(picture,2000010) && picture.index==30,
                  "Picture did not follow delayed presentation clock");
        }
        {
            CinematicPlayback p(root+"/ramp.znm",48000);waitReady(p);
            for(unsigned i=0;i<1000 && p.bufferedPictures()!=32;++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            check(p.bufferedPictures()==32,"Producer did not respect paused backpressure");
            p.setPlaying(true);float buffer[512];
            for(unsigned i=0;i<1000 && !p.underruns();++i)p.render(buffer,256);
            check(p.underruns()>0,"Starved picture consumer did not stall clock");
            const auto stalled=p.clockFrames();p.render(buffer,256);
            check(p.clockFrames()==stalled,"Clock advanced during video starvation");
            p.requestStop();p.render(buffer,256);
            check(p.state()==State::Stopped && std::all_of(buffer,buffer+512,[](float x){return x==0;}),
                  "Skip did not silence output");
        }
        for(const auto name:{"missing.znm","corrupt.znm","late.znm","overflow.znm"}){
            CinematicPlayback p(root+"/"+name,48000);
            for(unsigned i=0;i<5000 && !p.workerExited();++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            check(p.state()==State::Failed && !p.error().empty(),"Malformed/unprimable movie did not fail");
        }
        for(unsigned i=0;i<20;++i){
            CinematicPlayback p(root+"/ramp.znm",48000);p.requestStop();
            float buffer[8];p.render(buffer,4);
            check(p.state()==State::Stopped && p.clockFrames()==0 &&
                  std::all_of(buffer,buffer+8,[](float x){return x==0;}),"Cancel during load failed");
        }
        {
            CinematicPlayback p(root+"/ramp.znm",48000);waitReady(p);p.setPlaying(true);
            std::atomic<bool> stop{false},valid{true};
            std::thread audio([&]{
                float buffer[256];
                while(!stop.load() && p.state()==State::Ready){
                    p.render(buffer,128);
                    for(float value:buffer)if(!std::isfinite(value) || std::abs(value)>1)valid=false;
                    std::this_thread::yield();
                }
            });
            CinematicPicture image;
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
            while(p.state()==State::Ready && std::chrono::steady_clock::now()<deadline){
                p.takePicture(image);std::this_thread::yield();
            }
            stop=true;audio.join();p.takePicture(image);
            check(valid && p.state()==State::Finished && image.index==30,
                  "Concurrent audio/picture consumers failed");
        }
        std::cout<<"PASS 4 output rates, exact stereo interpolation/gain, pause, silent tail, held pictures, "
                    "bounded backpressure, starvation clock freeze, skip, load cancellation, malformed input "
                    "and concurrent audio/picture consumers\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<"\n";return 1;}
}
