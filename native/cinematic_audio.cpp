// SPDX-License-Identifier: LGPL-2.1-or-later
// Adapted from FFmpeg n7.1.1 libavcodec/vima.c, Copyright (c) 2012 Paul B Mahol.
// Modifications: standalone C++, bounded bit input, bounded PCM allocation.
// See notices/ffmpeg/COPYING.LGPLv2.1.
#include "cinematic_audio.hpp"
#include "vima_tables.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
namespace rq {
namespace {
void check(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
struct Bits {
    const std::vector<uint8_t> &data;size_t at=0;
    uint32_t get(unsigned count){
        check(count<=32 && count<=data.size()*8-at,"Truncated cinematic audio");
        uint32_t value=0;
        while(count--){value=(value<<1)|((data[at/8]>>(7-at%8))&1);++at;}
        return value;
    }
};
const auto &predictTable(){
    static const auto table=[]{
        std::array<std::array<uint16_t,64>,89> result{};
        for(unsigned step=0;step<89;++step)for(unsigned code=0;code<64;++code){
            int value=vima::ff_adpcm_step_table[step],sum=0;
            for(unsigned mask=32;mask;mask>>=1){if(code&mask)sum+=value;value>>=1;}
            result[step][code]=uint16_t(sum);
        }
        return result;
    }();
    return table;
}
}
CinematicPcm decodeCinematicAudio(const std::vector<uint8_t> &packet){
    check(packet.size()>=13 && packet.size()<=4*1024*1024,"Invalid cinematic audio packet size");
    Bits bits{packet};
    uint32_t frames=bits.get(32);
    if(frames==0xffffffffu){bits.get(32);frames=bits.get(32);}
    check(frames>0 && frames<=packet.size()*2 && frames<=262144,"Invalid cinematic sample count");
    int hint[2]{},pcm[2]{};
    hint[0]=bits.get(8);
    const unsigned channels=(hint[0]&0x80)?2:1;
    if(channels==2)hint[0]=(~hint[0])&255;
    pcm[0]=int16_t(bits.get(16));
    if(channels==2){hint[1]=int8_t(bits.get(8));pcm[1]=int16_t(bits.get(16));}
    CinematicPcm output;
    output.channels=channels;output.samples.resize(size_t(frames)*channels);
    const auto &predict=predictTable();
    for(unsigned channel=0;channel<channels;++channel){
        int step=hint[channel],value=pcm[channel];
        for(unsigned sample=0;sample<frames;++sample){
            step=std::clamp(step,0,88);
            const unsigned width=vima::size_table[step],code=bits.get(width);
            const unsigned sign=1u<<(width-1),magnitude=code&(sign-1);
            if(magnitude==sign-1)value=int16_t(bits.get(16));
            else{
                int delta=predict[step][magnitude<<(7-width)];
                if(magnitude)delta+=vima::ff_adpcm_step_table[step]>>(width-1);
                if(code&sign)delta=-delta;
                value=std::clamp(value+delta,-32768,32767);
            }
            output.samples[size_t(sample)*channels+channel]=int16_t(value);
            step+=vima::step_index_tables[width-2][magnitude];
        }
    }
    return output;
}
}
