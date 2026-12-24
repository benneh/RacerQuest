// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cantina_background.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
int main(int argc,char **argv) {
    try {
        require(argc==5,"cantina_background_tests executable placements profiles poses");
        const auto meta=readCantinaBackgroundMetadata(argv[1]);std::ifstream input(argv[2]);CantinaBackgroundLayout layout;unsigned cases=0;float worst=0;
        input>>std::ws;
        while(input.peek()!=EOF) {
            OriginalRandom random;int kind;uint32_t expectedRandom;unsigned selection;
            input>>random.state>>kind>>expectedRandom>>selection;layout=originalCantinaBackground(meta,kind==1,random);
            require(random.state==expectedRandom&&layout.patronWaypoint-9==selection&&layout.patronWaypoint!=layout.visitorWaypoint,"Original cantina seating/RNG differs");
            for(unsigned i=0;i<4;++i) {
                int state;Vec3 p,t;float h,target;input>>state>>p.x>>p.y>>p.z>>t.x>>t.y>>t.z>>h>>target;
                const auto actual=i==0?layout.standingPosition:i==1?layout.visitorPosition:layout.actors[i==2?1:0].position;
                const auto heading=i<2?layout.standingHeading:layout.actors[i==2?1:0].heading;
                require(state==(i==0?17:i==1?layout.visitorState:i==2?46:42)&&length(t-p)==0&&h==target,"Original cantina entry command differs");
                worst=std::max({worst,std::abs(actual.x-p.x),std::abs(actual.y-p.y),std::abs(actual.z-p.z),std::abs(heading-h)});
            }
            require(bool(input)&&worst==0,"Original cantina placement differs");++cases;input>>std::ws;
        }
        require(cases==512,"Incomplete cantina placement fixture");
        std::ifstream clips(argv[3]);unsigned count=0,index,model;float scale,speed,time,start,end,blend,transition;int loop;
        while(clips>>index>>model>>scale>>speed>>time>>start>>end>>loop>>blend>>transition) {
            const auto &p=layout.actors.at(index);
            require(p.model==model&&p.scale==scale&&p.speed==speed&&p.start==time&&p.start==start&&p.end==end&&p.loop==bool(loop)&&p.loopTransition==blend&&p.transition==transition,"Original cantina clip settings differ");++count;
        }
        require(count==2,"Incomplete cantina clips");std::ifstream poses(argv[4]);count=0;float pivot;
        while(poses>>index>>pivot) {
            const auto actual=frontendActorPose(layout.actors.at(index),pivot);
            for(unsigned i=0;i<16;++i){float expected;poses>>expected;worst=std::max(worst,std::abs(actual.m[i]-expected));}
            require(bool(poses)&&worst<.0003f,"Original cantina pivot pose differs");++count;
        }
        require(count==6,"Incomplete cantina poses");
        std::cout<<"PASS 512 original four-character cantina layouts, exclusive seats and exact RNG; two fixed profiles and six pivot poses; error="<<worst<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
