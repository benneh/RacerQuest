// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_workers.hpp"
#include "frontend.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==3,"garage_worker_tests executable oracle");std::ifstream input(argv[2]);
        std::string line;unsigned entries=0,motions=0;
        while(std::getline(input,line)) {
            std::istringstream row(line);char kind;row>>kind;
            OriginalRandom random;uint32_t expectedRandom;OriginalSoundRequest sound{-1};unsigned count;
            if(kind=='E') {
                int state,clip,loop;float speed,delay,startTime,start,end,transition,loopTransition;
                row>>state>>speed>>random.state>>expectedRandom>>delay>>clip>>startTime>>start>>end>>loop>>transition>>loopTransition>>count;
                float actualDelay=0;sound=originalGarageWorkerEntry(state,actualDelay,random);
                const auto profile=readFrontendDroidProfile(argv[1],0,state);
                require(actualDelay==delay&&random.state==expectedRandom,"Worker entry pause/RNG differs from original");
                require(profile.start==start&&profile.end==end&&startTime==start&&profile.loop==bool(loop)&&
                    profile.transition==transition&&profile.loopTransition==loopTransition,"Worker clip settings differ from original");
                const int wantedClip=state==7?19:state==8?20:state==9?21:state==13?3:state==14?4:5;
                require(clip==wantedClip,"Worker clip mapping differs");++entries;
            }else {
                require(kind=='M',"Invalid worker oracle row");GarageWorkerBehavior state;int expectedState;
                float dt,time,end,expectedElapsed;
                row>>state.state>>random.state>>state.elapsed>>state.delay>>dt>>time>>end>>expectedState>>expectedElapsed>>expectedRandom>>count;
                sound=advanceGarageWorkerBehavior(state,time,end,dt,random);
                if(state.state!=expectedState||state.elapsed!=expectedElapsed||random.state!=expectedRandom)
                    std::cerr<<"Worker motion "<<motions<<" state="<<state.state<<" wanted="<<expectedState<<" RNG="<<random.state<<" wanted="<<expectedRandom<<'\n';
                require(state.state==expectedState&&state.elapsed==expectedElapsed&&random.state==expectedRandom,"Worker animation dispatch differs from original");++motions;
            }
            require(count==(sound.sound>=0?1u:0u),"Worker sound count differs");
            if(count) {
                OriginalSoundRequest wanted;int loop;row>>wanted.sound>>wanted.priority>>wanted.pitch>>wanted.volume>>loop;
                require(sound.sound==wanted.sound&&sound.priority==wanted.priority&&sound.pitch==wanted.pitch&&sound.volume==wanted.volume&&sound.loop==bool(loop),"Worker sound parameters differ");
            }
            require(bool(row),"Truncated worker oracle");
        }
        require(entries==90&&motions==2400,"Incomplete worker oracle");
        std::cout<<"PASS "<<entries<<" original garage work profiles/entry pauses and "<<motions<<" animation transitions, loop sound requests and RNG states\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
