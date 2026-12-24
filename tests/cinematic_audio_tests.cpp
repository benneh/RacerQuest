// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_audio.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
static void check(bool ok){if(!ok)throw std::runtime_error("Cinematic audio test failed");}
struct Writer {
    std::vector<uint8_t> data;unsigned at=0;
    void put(uint32_t value,unsigned count){
        while(count--){
            if(at%8==0)data.push_back(0);
            data[at/8]|=((value>>count)&1)<<(7-at%8);++at;
        }
    }
    std::vector<uint8_t> packet(){if(data.size()<13)data.resize(13);return data;}
};
static bool rejects(const std::vector<uint8_t> &packet){
    try{decodeCinematicAudio(packet);return false;}catch(const std::runtime_error &){return true;}
}
int main(){
    try{
        Writer mono;mono.put(3,32);mono.put(0,8);mono.put(1000,16);mono.put(0,12);
        auto pcm=decodeCinematicAudio(mono.packet());
        check(pcm.channels==1 && pcm.samples==std::vector<int16_t>({1000,1000,1000}));
        Writer stereo;stereo.put(3,32);stereo.put(255,8);stereo.put(1000,16);
        stereo.put(0,8);stereo.put(uint16_t(-1000),16);stereo.put(0,24);
        pcm=decodeCinematicAudio(stereo.packet());
        check(pcm.channels==2 && pcm.samples==std::vector<int16_t>({1000,-1000,1000,-1000,1000,-1000}));
        Writer escape;escape.put(3,32);escape.put(0,8);escape.put(0,16);
        for(int16_t value:{int16_t(-32768),int16_t(32767),int16_t(-25)}){
            escape.put(7,4);escape.put(uint16_t(value),16);
        }
        check(decodeCinematicAudio(escape.packet()).samples==std::vector<int16_t>({-32768,32767,-25}));
        Writer wrapped;wrapped.put(0xffffffffu,32);wrapped.put(0,32);
        wrapped.put(3,32);wrapped.put(0,8);wrapped.put(1000,16);wrapped.put(0,12);
        check(decodeCinematicAudio(wrapped.packet()).samples==std::vector<int16_t>({1000,1000,1000}));
        Writer saturation;saturation.put(2,32);saturation.put(88,8);saturation.put(32767,16);
        saturation.put(62,7);saturation.put(126,7);
        check(decodeCinematicAudio(saturation.packet()).samples==std::vector<int16_t>({32767,-31227}));
        unsigned invalid=0;
        for(unsigned length=0;length<13;++length){check(rejects(std::vector<uint8_t>(length)));++invalid;}
        for(uint32_t count:{0u,20u,262145u,0xfffffffeu}){
            Writer bad;bad.put(count,32);bad.put(0,8);bad.put(0,16);
            check(rejects(bad.packet()));++invalid;
        }
        std::cout<<"PASS mono/stereo, signed escapes, extended header and clipping; "<<invalid
                 <<" invalid/truncated audio packets rejected\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<"\n";return 1;}
}
