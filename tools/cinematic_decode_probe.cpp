// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_stream.hpp"
#include "cinematic_video.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <zlib.h>
int main(int argc,char **argv){
    try{
        if(argc!=3)throw std::runtime_error("cinematic_decode_probe movie.znm output-prefix");
        rq::CinematicStream stream(argv[1]);
        const auto info=stream.info();
        rq::CinematicVideo video(info.width,info.height);
        rq::CinematicFrame frame;
        std::ofstream crc(std::string(argv[2])+".crc");
        if(!crc)throw std::runtime_error("Cannot create cinematic checksum output");
        std::vector<double> timings;
        unsigned index=0;
        while(stream.next(frame))for(const auto &packet:frame.packets){
            if(packet.kind!=rq::CinematicPacket::Kind::Video)continue;
            const auto start=std::chrono::steady_clock::now();
            const auto &pixels=video.decode(packet.data);
            timings.push_back(std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-start).count());
            const auto hash=crc32(0,reinterpret_cast<const Bytef *>(pixels.data()),pixels.size()*2);
            crc<<index<<" "<<frame.index<<" "<<unsigned(packet.data[18])<<" "<<hash<<"\n";
            if(index==120){
                std::ofstream image(std::string(argv[2])+".ppm",std::ios::binary);
                image<<"P6\n"<<info.width<<" "<<info.height<<"\n255\n";
                for(auto color:pixels){
                    const uint8_t rgb[]{uint8_t(((color>>11)&31)*255/31),
                        uint8_t(((color>>5)&63)*255/63),uint8_t((color&31)*255/31)};
                    image.write(reinterpret_cast<const char *>(rgb),3);
                }
                if(!image)throw std::runtime_error("Cannot write cinematic preview");
            }
            ++index;
        }
        if(!crc)throw std::runtime_error("Cannot write cinematic checksums");
        std::sort(timings.begin(),timings.end());
        std::cout<<"PASS decoded_frames="<<index;
        if(!timings.empty())std::cout<<" p95_ms="<<timings[size_t((timings.size()-1)*.95)]
                                   <<" max_ms="<<timings.back();
        std::cout<<"\n";
    }catch(const std::exception &error){std::cerr<<error.what()<<"\n";return 1;}
}
