// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_stream.hpp"
#include <iostream>
int main(int argc,char **argv) {
    try {
        if(argc<2)throw std::runtime_error("cinematic_probe movie.znm [...]");
        for(int i=1;i<argc;++i) {
            rq::CinematicStream stream(argv[i]);
            auto info=stream.info();
            rq::CinematicFrame frame;
            uint64_t video=0,audio=0,bytes=0,maxPacket=0;
            while(stream.next(frame))for(const auto &packet:frame.packets) {
                if(packet.kind==rq::CinematicPacket::Kind::Video)++video;else ++audio;
                bytes+=packet.data.size();maxPacket=std::max(maxPacket,uint64_t(packet.data.size()));
            }
            std::cout<<argv[i]<<" frames="<<info.frames<<" width="<<info.width<<" height="<<info.height
                     <<" frame_us="<<info.frameMicroseconds<<" sample_rate="<<info.sampleRate
                     <<" channels="<<info.channels<<" video_packets="<<video<<" audio_packets="<<audio
                     <<" payload_bytes="<<bytes<<" max_packet="<<maxPacket<<"\n";
        }
    }catch(const std::exception &error){std::cerr<<error.what()<<"\n";return 1;}
}
