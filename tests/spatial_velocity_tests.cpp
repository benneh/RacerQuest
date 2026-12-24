// SPDX-License-Identifier: AGPL-3.0-or-later
#include "spatial_velocity.hpp"
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
float number(uint32_t bits){float x;std::memcpy(&x,&bits,4);return x;}
uint32_t bits(float x){uint32_t n;std::memcpy(&n,&x,4);return n;}
int main(int argc,char **argv){unsigned rows=0;try{
    if(argc!=2)throw std::runtime_error("spatial_velocity_tests fixture");std::ifstream in(argv[1]);char kind;unsigned source=0,listener=0;
    while(in>>kind){++rows;uint32_t raw[3],expected[3];
        if(kind=='S'){
            uint32_t mutated[3];for(auto &n:raw)in>>n;for(auto &n:mutated)in>>n;for(auto &n:expected)in>>n;
            Vec3 v{number(raw[0]),number(raw[1]),number(raw[2])};const auto result=originalSpatialSourceVelocity(v);
            const float changed[]{v.x,v.y,v.z},output[]{result.x,result.y,result.z};
            for(unsigned i=0;i<3;++i)if(bits(changed[i])!=mutated[i]||bits(output[i])!=expected[i])throw std::runtime_error("Source velocity differs from owned routine");++source;
        }else if(kind=='L'){
            unsigned enabled;in>>enabled;for(auto &n:raw)in>>n;for(auto &n:expected)in>>n;
            const auto result=originalSpatialListenerVelocity({number(raw[0]),number(raw[1]),number(raw[2])},enabled!=0);
            if(bool(result)!=bool(enabled))throw std::runtime_error("Listener availability differs");
            if(result){const float output[]{result->x,result->y,result->z};for(unsigned i=0;i<3;++i)if(bits(output[i])!=expected[i])throw std::runtime_error("Listener velocity differs from owned routine");}++listener;
        }else throw std::runtime_error("Unknown fixture row");
        if(!in)throw std::runtime_error("Truncated velocity fixture");
    }
    if(source<2000||listener!=source*2)throw std::runtime_error("Incomplete original velocity coverage");
    std::cout<<"PASS owned velocity wrappers:source="<<source<<" listener="<<listener<<";bit-exact output and source mutation;finite inputs only\n";return 0;
}catch(const std::exception &e){std::cerr<<"row "<<rows<<": "<<e.what()<<'\n';return 1;}}
