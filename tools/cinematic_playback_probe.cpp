// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_playback.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <zlib.h>
int main(int argc,char **argv){
    try{
        if(argc!=3)throw std::runtime_error("cinematic_playback_probe movie.znm output");
        using State=rq::CinematicPlayback::State;
        const auto start=std::chrono::steady_clock::now();
        rq::CinematicPlayback player(argv[1],48000);
        while(player.state()==State::Loading && std::chrono::steady_clock::now()-start<std::chrono::seconds(30))
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if(player.state()!=State::Ready)throw std::runtime_error("Playback load failed: "+player.error());
        const double readyMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::ofstream crc(argv[2]);if(!crc)throw std::runtime_error("Cannot create presentation checksum file");
        rq::CinematicPicture picture;
        unsigned pictures=0;
        std::vector<double> callbacks;
        auto take=[&]{
            if(player.takePicture(picture)){
                crc<<picture.index<<" "<<crc32(0,reinterpret_cast<const Bytef *>(picture.pixels.data()),
                                               picture.pixels.size()*2)<<"\n";
                ++pictures;
            }
        };
        player.setPlaying(true);
        float output[800];
        while(player.state()==State::Ready && std::chrono::steady_clock::now()-start<std::chrono::seconds(60)){
            take();
            const auto before=player.clockFrames(),callbackStart=uint64_t(
                std::chrono::steady_clock::now().time_since_epoch().count());
            player.render(output,400);
            callbacks.push_back(double(std::chrono::steady_clock::now().time_since_epoch().count()-callbackStart)*
                std::chrono::steady_clock::period::num/std::chrono::steady_clock::period::den*1000);
            for(float sample:output)if(!std::isfinite(sample) || std::abs(sample)>1.00001f)
                throw std::runtime_error("Invalid output PCM");
            take();
            if(player.clockFrames()==before)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        take();
        if(player.state()!=State::Finished)throw std::runtime_error("Playback did not finish: "+player.error());
        std::sort(callbacks.begin(),callbacks.end());
        std::cout<<"PASS pictures="<<pictures<<" clock_us="<<player.clockMicroseconds()
                 <<" ready_ms="<<readyMs<<" callback_p95_ms="<<callbacks[size_t((callbacks.size()-1)*.95)]
                 <<" accelerated_starvations="<<player.underruns()<<"\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<"\n";return 1;}
}
