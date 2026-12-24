// SPDX-License-Identifier: AGPL-3.0-or-later
#include "android_cinematic.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace rq;
using Clock=std::chrono::steady_clock;
void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
void waitExit(AndroidCinematic &movie){
    const auto deadline=Clock::now()+std::chrono::seconds(3);
    while(!movie.workerExited() && Clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    check(movie.workerExited(),"Control worker failed to exit");
}
int main(int argc,char **argv){
    try{
        check(argc==3,"cinematic_device_probe movie finish|skip");
        const bool finish=std::string(argv[2])=="finish";
        {
            AndroidCinematic missing(std::string(argv[1])+".missing");
            missing.setVolume(0);
            waitExit(missing);
            check(missing.state()==AndroidCinematic::State::Failed && !missing.error().empty(),
                  "Missing film did not fail safely");
        }
        for(unsigned i=0;i<8;++i){
            AndroidCinematic cancelled(argv[1]);
            cancelled.setVolume(0);cancelled.requestStop();waitExit(cancelled);
            check(cancelled.state()==AndroidCinematic::State::Stopped,"Load cancellation failed");
        }
        AndroidCinematic movie(argv[1]);
        movie.setVolume(0); // No audible output, including while testing the real AAudio path.
        auto deadline=Clock::now()+std::chrono::seconds(5);
        while(movie.state()==AndroidCinematic::State::Loading && Clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        check(movie.state()==AndroidCinematic::State::Ready,movie.error().c_str());
        check(movie.clockMicroseconds()==0 && movie.submittedMicroseconds()==0,"Paused startup advanced");
        const auto metadata=movie.info();
        check(metadata.frames && metadata.width && metadata.height,"Missing film metadata");
        movie.setPlaying(true);
        const auto start=Clock::now();
        CinematicPicture picture;
        uint64_t previous=0,maxLag=0,lastPictureTime=0;
        unsigned pictures=0,pauseChecks=0;
        bool paused=false,resumed=false;
        int warmXruns=-1;
        uint64_t frozen=0;
        while(true){
            auto elapsed=std::chrono::duration<double>(Clock::now()-start).count();
            check(elapsed<210,"Film did not complete");
            check(movie.state()!=AndroidCinematic::State::Failed,movie.error().c_str());
            if(elapsed>=1 && warmXruns<0)warmXruns=movie.underruns();
            if(elapsed>=2 && !paused){movie.setPlaying(false);paused=true;}
            if(elapsed>=2.3 && !resumed){
                if(!pauseChecks)frozen=movie.clockMicroseconds();
                else check(movie.clockMicroseconds()==frozen,"Speaker clock moved after pause drained");
                ++pauseChecks;
            }
            if(elapsed>=2.6 && !resumed){movie.setPlaying(true);resumed=true;}
            auto heard=movie.clockMicroseconds(),submitted=movie.submittedMicroseconds();
            check(heard>=previous && heard<=submitted,"Invalid heard/submitted clock");
            maxLag=std::max(maxLag,submitted-heard);previous=heard;
            if(movie.takePicture(picture)){
                check(picture.timeMicroseconds>=lastPictureTime &&
                      picture.timeMicroseconds<=movie.clockMicroseconds(),"Picture ahead of speaker");
                check(picture.pixels.size()==size_t(metadata.width)*metadata.height,"Invalid picture size");
                lastPictureTime=picture.timeMicroseconds;++pictures;
            }
            if(movie.state()==AndroidCinematic::State::Finished)break;
            if(!finish && elapsed>=5){
                movie.requestStop();waitExit(movie);
                check(movie.state()==AndroidCinematic::State::Stopped,"Skip did not stop");
                auto stopped=movie.submittedMicroseconds();
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                check(movie.submittedMicroseconds()==stopped,"Clock advanced after skip closed output");
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        waitExit(movie);
        check(pauseChecks>10 && resumed && pictures>1,"Pause/resume or picture checks not exercised");
        check(movie.timestampCount()>100,"Speaker timestamps unavailable");
        check(maxLag<250000,"Unexpectedly long audio presentation delay");
        if(finish){
            const auto duration=uint64_t(metadata.frames)*metadata.frameMicroseconds;
            check(movie.clockMicroseconds()>=duration &&
                  movie.clockMicroseconds()-duration<=1000000/movie.sampleRate()+1,"Premature finish");
        }
        std::cout<<"{\"passed\":true,\"muted\":true,\"finish\":"<<(finish?"true":"false")
                 <<",\"pictures\":"<<pictures<<",\"rate\":"<<movie.sampleRate()
                 <<",\"callbacks\":"<<movie.callbackCount()<<",\"timestamps\":"<<movie.timestampCount()
                 <<",\"maxSubmittedLeadUs\":"<<maxLag<<",\"clockUs\":"<<movie.clockMicroseconds()
                 <<",\"warmXruns\":"<<movie.underruns()-warmXruns
                 <<",\"decoderStarvations\":"<<movie.starvationCount()<<",\"pauseChecks\":"<<pauseChecks<<"}\n";
        return 0;
    }catch(const std::exception &e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
