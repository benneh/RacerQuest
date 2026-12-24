// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include "physics.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
int main(int argc,char **argv) {
    try {
        require(argc==2,"pilot_idle_tests oracle");std::ifstream input(argv[1]);unsigned slot,cases=0,playerDrifts=0,npcChanceFrames=0;ShopPilotState s;
        float dt,time,end,elapsed,delay;OriginalRandom random;input>>std::ws;
        while(input.peek()!=EOF) {
            input>>slot>>s.state>>dt>>random.state>>time>>end>>elapsed>>delay;
            input>>s.position.x>>s.position.y>>s.position.z>>s.target.x>>s.target.y>>s.target.z;
            PilotIdleFrame expected;int waypoint;uint32_t expectedRandom;
            input>>expected.elapsed>>expected.delay>>expected.position.x>>expected.position.y>>expected.position.z>>expected.nextState>>waypoint>>expectedRandom;
            auto peek=random;const bool chance=int(double(peek.next())*0x1p-31*101)==0;
            const auto actual=originalPilotIdleFrame(s,slot,elapsed,delay,time,end,dt,random);
            if(actual.elapsed!=expected.elapsed||actual.delay!=expected.delay||length(actual.position-expected.position)!=0||actual.nextState!=expected.nextState||actual.checkWaypoint!=bool(waypoint)||random.state!=expectedRandom) {
                std::cerr<<"Idle case "<<cases<<" state="<<s.state<<" slot="<<slot<<" elapsed="<<actual.elapsed<<'/'<<expected.elapsed<<" position error="<<length(actual.position-expected.position)<<'\n';
                throw std::runtime_error("Original pilot idle frame differs");
            }
            if(length(actual.position-s.position)>0){require(slot==28,"NPC received player-only idle drift correction");++playerDrifts;}
            if(slot!=28&&s.state==17&&actual.nextState<0&&chance)++npcChanceFrames;
            require(bool(input),"Truncated idle fixture");++cases;input>>std::ws;
        }
        require(cases==1800&&playerDrifts>50&&npcChanceFrames>100,"Incomplete idle correction coverage");
        std::cout<<"PASS 1800 original player/NPC idle frames, exact timers/positions/RNG and transition requests; "<<playerDrifts<<" player corrections, "<<npcChanceFrames<<" uncorrected NPC chance frames\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
