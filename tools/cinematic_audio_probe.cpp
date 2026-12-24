// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_stream.hpp"
#include "cinematic_audio.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <zlib.h>
int main(int argc,char **argv){
    try{
        if(argc!=3)throw std::runtime_error("cinematic_audio_probe movie.znm output-prefix");
        rq::CinematicStream stream(argv[1]);
        rq::CinematicFrame frame;
        std::ofstream crc(std::string(argv[2])+".audio-crc");
        if(!crc)throw std::runtime_error("Cannot create audio checksums");
        std::vector<double> timings;
        unsigned index=0;uint64_t total=0;
        while(stream.next(frame))for(const auto &packet:frame.packets){
            if(packet.kind!=rq::CinematicPacket::Kind::Audio)continue;
            const auto start=std::chrono::steady_clock::now();
            const auto pcm=rq::decodeCinematicAudio(packet.data);
            timings.push_back(std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-start).count());
            const auto hash=crc32(0,reinterpret_cast<const Bytef *>(pcm.samples.data()),pcm.samples.size()*2);
            crc<<index++<<" "<<frame.index<<" "<<pcm.frames()<<" "<<pcm.channels<<" "<<hash<<"\n";
            total+=pcm.frames();
        }
        if(!crc)throw std::runtime_error("Cannot write audio checksums");
        std::sort(timings.begin(),timings.end());
        std::cout<<"PASS packets="<<index<<" sample_frames="<<total;
        if(!timings.empty())std::cout<<" p95_ms="<<timings[size_t((timings.size()-1)*.95)]
                                   <<" max_ms="<<timings.back();
        std::cout<<"\n";
    }catch(const std::exception &error){std::cerr<<error.what()<<"\n";return 1;}
}
