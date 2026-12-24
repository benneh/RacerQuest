// SPDX-License-Identifier: AGPL-3.0-or-later
#include "spatial_velocity.hpp"
#include "sound_events.hpp"
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
float number(uint32_t bits){float x;std::memcpy(&x,&bits,4);return x;}
uint32_t bits(float x){uint32_t n;std::memcpy(&n,&x,4);return n;}
int main(int argc,char **argv){unsigned rows=0;try{
    if(argc!=2)throw std::runtime_error("spatial_motion_tests fixture");std::ifstream in(argv[1]);char kind;unsigned sources=0,listeners=0,positions=0;float worst=0;
    while(in>>kind){++rows;uint32_t a[3],b[3],out[3];unsigned present;std::optional<Vec3> result;
        if(kind=='M'||kind=='N'){
            unsigned followed=0,created=0,motion=0,doppler=0,available=0;double dt;
            if(kind=='M')in>>followed>>created>>motion>>doppler>>dt;else in>>available>>doppler>>dt;
            for(auto &x:a)in>>x;for(auto &x:b)in>>x;in>>present;for(auto &x:out)in>>x;
            const Vec3 current{number(a[0]),number(a[1]),number(a[2])},previous{number(b[0]),number(b[1]),number(b[2])};
            if(kind=='M'){result=originalSpatialSourceMotion(current,previous,dt,motion,doppler,created,followed);++sources;}
            else {result=originalSpatialListenerMotion(current,previous,dt,available,doppler);++listeners;}
            if(bool(result)!=bool(present))throw std::runtime_error("Original motion gate differs");
            if(result){const float values[]{result->x,result->y,result->z};for(unsigned i=0;i<3;++i){const float expected=number(out[i]),error=std::abs(values[i]-expected);worst=std::max(worst,error);if(!std::isfinite(values[i])||error>std::max(1e-5f,std::abs(expected)*1e-6f))throw std::runtime_error("Original motion velocity differs");}}
        }else if(kind=='P'){
            unsigned follows,stored;in>>follows;for(auto &x:a)in>>x;for(auto &x:out)in>>x;in>>stored;
            VehicleSoundEvents events;OriginalSoundRequest request;request.followsSource=follows;events.emit(request,{number(a[0]),number(a[1]),number(a[2])});
            const auto &sound=events.sounds[0];const float xyz[]{sound.source.x,sound.source.y,sound.source.z};
            if(sound.request.followsSource!=bool(stored))throw std::runtime_error("Source-follow metadata differs");
            for(unsigned i=0;i<3;++i)if(bits(xyz[i])!=out[i])throw std::runtime_error("Sound request position was rescaled");++positions;
        }else throw std::runtime_error("Unknown motion fixture row");
        if(!in)throw std::runtime_error("Truncated motion fixture");
    }
    if(sources<6000||listeners<3000||positions!=256)throw std::runtime_error("Incomplete motion fixture");
    // Native boundary: malformed timing must not create unbounded mixer rates.
    if(originalSpatialSourceMotion({1,2,3},{},0,true,true)||originalSpatialListenerMotion({1,2,3},{},-1,true,true))throw std::runtime_error("Invalid timing accepted");
    std::cout<<"PASS owned spatial motion:source="<<sources<<" listener="<<listeners<<" request="<<positions<<" max velocity error="<<worst<<";new/motion/doppler gates and native invalid-dt guard\n";return 0;
}catch(const std::exception &e){std::cerr<<"row "<<rows<<": "<<e.what()<<'\n';return 1;}}
