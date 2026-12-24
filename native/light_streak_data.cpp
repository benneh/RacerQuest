// SPDX-License-Identifier: AGPL-3.0-or-later
#include "light_streak.hpp"
#include "racer_data.hpp"
namespace rq {
LightStreakPoints readLightStreakPoints(const Bytes &model){
    LightStreakPoints points;size_t cursor=4;unsigned roots=0;
    while(model.u32(cursor)!=0xffffffff){if(++roots>256)throw std::runtime_error("Light-streak header root limit");cursor+=4;}
    cursor+=4;if(model.u32(cursor)!=0x44617461)return points;
    const auto words=model.u32(cursor+4);cursor+=8;
    if(words>100000)throw std::runtime_error("Light-streak Data word limit");
    const size_t end=cursor+size_t(words)*4;model.check(cursor,size_t(words)*4);
    unsigned slot=0;
    while(cursor<end){
        if(model.u32(cursor)==0x4c537472){
            if(end-cursor<16)throw std::runtime_error("Truncated light-streak point");
            const auto p=model.vec(cursor+4);
            if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))throw std::runtime_error("Invalid light-streak point");
            if(slot<points.size())points[slot]={true,p};cursor+=16;
        }else cursor+=4;
        ++slot;
    }return points;
}
}
