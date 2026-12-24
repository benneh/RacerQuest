// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_sites.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==4,"garage_background_tests placements profiles poses");
        std::ifstream input(argv[1]);unsigned cases=0;float worst=0;std::array<FrontendActorProfile,2> profiles;
        input>>std::ws;
        while(input.peek()!=EOF) {
            OriginalRandom random;FrontendGarageBounds bounds{};uint32_t expectedRandom;input>>random.state;
            for(auto &p:bounds[1])input>>p.x>>p.y>>p.z;input>>expectedRandom;
            profiles=originalGarageBackground(bounds,random);require(random.state==expectedRandom,"Original background placement RNG differs");
            for(unsigned i=0;i<2;++i) {
                int state;Vec3 point;float heading,target;input>>state>>point.x>>point.y>>point.z>>heading>>target;
                require(state==int(40+i)&&heading==target,"Original background state/target differs");
                worst=std::max({worst,std::abs(profiles[i].position.x-point.x),std::abs(profiles[i].position.y-point.y),std::abs(profiles[i].position.z-point.z),std::abs(profiles[i].heading-heading)});
            }
            require(bool(input),"Truncated background placement fixture");require(worst==0,"Original background placement differs");++cases;input>>std::ws;
        }
        require(cases==512,"Incomplete background placement fixture");
        std::ifstream clips(argv[2]);unsigned count=0,index,model;float scale,speed,time,start,end,loopTime,transition;int loop;
        while(clips>>index>>model>>scale>>speed>>time>>start>>end>>loop>>loopTime>>transition) {
            const auto &p=profiles.at(index);
            require(p.model==model&&p.scale==scale&&p.speed==speed&&p.start==time&&p.start==start&&p.end==end&&p.loop==bool(loop)&&p.loopTransition==loopTime&&p.transition==transition,"Original background animation profile differs");++count;
        }
        require(count==2,"Incomplete background profile fixture");std::ifstream poses(argv[3]);count=0;float pivot;
        while(poses>>index>>pivot) {
            const auto actual=frontendActorPose(profiles.at(index),pivot);
            for(unsigned n=0;n<16;++n){float expected;poses>>expected;worst=std::max(worst,std::abs(actual.m[n]-expected));}
            require(bool(poses)&&worst<.0003f,"Original background pivot pose differs");++count;
        }
        require(count==6,"Incomplete background pose fixture");
        std::cout<<"PASS 512 original paired background placements and exact RNG, two animation profiles and six pivot poses; maximum error="<<worst<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
