// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_video.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void check(bool ok){if(!ok)throw std::runtime_error("Cinematic video test failed");}
static std::vector<uint8_t> packet(unsigned codec,unsigned seq=0,unsigned rotate=0){
    std::vector<uint8_t> p(560);
    p[8]=16;p[12]=8;p[16]=seq;p[18]=codec;p[19]=rotate;
    p[40+35*2]=0xe0;p[41+35*2]=0x07;
    return p;
}
static bool reject(CinematicVideo &video,const std::vector<uint8_t> &p){
    try{video.decode(p);return false;}catch(const std::runtime_error &){return true;}
}
int main(){
    try{
        auto solid=packet(2,0,2);
        solid.insert(solid.end(),{0xfe,0x00,0xf8,0xfe,0x00,0xf8});
        CinematicVideo video(16,8);
        auto red=video.decode(solid);
        check(red.size()==128 && std::all_of(red.begin(),red.end(),[](auto p){return p==0xf800;}));
        check(video.decode(packet(3,1))==red);
        auto indexed=packet(8);indexed.insert(indexed.end(),{255,35});
        auto green=video.decode(indexed);
        check(std::all_of(green.begin(),green.end(),[](auto p){return p==0x07e0;}));
        auto packed=packet(5);packed.insert(packed.end(),{255,255,255,255});
        auto white=video.decode(packed);
        check(std::all_of(white.begin(),white.end(),[](auto p){return p==0xffff;}));
        unsigned rejected=0;
        for(unsigned length=0;length<560;++length){
            CinematicVideo fresh(16,8);
            check(reject(fresh,std::vector<uint8_t>(length)));++rejected;
        }
        for(unsigned opcode:{0xf5,0xf7,0xf8,0xfd,0xfe,0xff}){
            auto bad=packet(2);bad.push_back(uint8_t(opcode));
            CinematicVideo fresh(16,8);
            check(reject(fresh,bad));
            check(reject(fresh,solid)); // Failed partial history cannot be reused.
            ++rejected;
        }
        for(unsigned codec:{0,5,6,8,1,7,9}){
            CinematicVideo fresh(16,8);
            check(reject(fresh,packet(codec)));++rejected;
        }
        auto bad=solid;bad[8]=8;
        CinematicVideo changed(16,8);check(reject(changed,bad));++rejected;
        bad=solid;bad[19]=3;
        CinematicVideo rotation(16,8);check(reject(rotation,bad));++rejected;
        std::cout<<"PASS solid blocks, indexed/RGB RLE, history rotation; "<<rejected
                 <<" corrupt packets rejected, including nested truncation and poisoned-state reuse\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<"\n";return 1;}
}
