// SPDX-License-Identifier: AGPL-3.0-or-later
#include "watto_behavior.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
using namespace rq;
void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==4,"watto_behavior_tests executable behavior-oracle clips-oracle");
        const auto profiles=readWattoProfiles(argv[1]);const auto route=readWattoRoute(argv[1]);
        std::ifstream clips(argv[3]);unsigned state,clip;float start,low,high,entry,blend;bool loop;unsigned clipCases=0;
        while(clips>>state>>clip>>start>>low>>high>>loop>>entry>>blend) {
            const auto &p=profiles.at(state-0x1d);
            require(p.start==start&&start==low&&p.end==high&&p.loop==loop&&p.transition==entry&&p.loopTransition==blend,"Watto original clip mismatch");++clipCases;
        }
        require(clipCases==11,"Missing Watto clip cases");
        std::ifstream in(argv[2]);std::string line;unsigned entries=0,motions=0;float error=0;
        while(std::getline(in,line)) {
            std::istringstream row(line);char kind;row>>kind;
            if(kind=='E') {
                int state;unsigned pilot;uint32_t flags,expectedRandom;OriginalRandom random;float expectedDelay;unsigned count;
                row>>state>>pilot>>flags>>random.state>>expectedRandom>>expectedDelay>>count;
                std::vector<std::array<int,5>> calls;
                const auto delay=originalWattoEntry(state,pilot,random,[&](auto lines,auto &){if((flags&0x30)==0x10)calls.push_back(lines);});
                if(delay!=expectedDelay||random.state!=expectedRandom)std::cerr<<"Entry "<<entries<<" delay="<<delay<<" expected="<<expectedDelay<<" random="<<random.state<<" expected="<<expectedRandom<<'\n';
                require(delay==expectedDelay&&random.state==expectedRandom&&calls.size()==count,"Watto entry delay/dispatch/RNG mismatch");
                for(auto got:calls){std::array<int,5> want;for(auto &v:want)row>>v;require(got==want,"Watto ambient lines mismatch");}++entries;
            }else {
                WattoBehavior s,expected;int waypoint;float dt,time;OriginalRandom random;uint32_t expectedRandom;
                row>>s.state>>waypoint>>s.position.x>>s.position.y>>s.position.z>>s.heading>>s.targetHeading>>dt>>s.elapsed>>s.delay>>time>>s.reached>>random.state;
                s.target=route.at(waypoint-3);const auto end=profiles.at(s.state-0x1d).end;
                row>>expected.state>>expected.position.x>>expected.position.y>>expected.position.z>>expected.target.x>>expected.target.y>>expected.target.z>>expected.heading>>expected.targetHeading>>expected.reached>>expectedRandom;
                const auto old=s;advanceWattoBehavior(s,route,time,end,dt,random);
                const float deviation=std::max({length(s.position-expected.position),length(s.target-expected.target),std::abs(s.heading-expected.heading),std::abs(s.targetHeading-expected.targetHeading)});
                if(deviation>.001f||s.state!=expected.state||s.reached!=expected.reached||random.state!=expectedRandom)std::cerr<<"Motion "<<motions<<" prior="<<old.state<<" state="<<s.state<<" expected="<<expected.state<<" error="<<deviation<<" reached="<<s.reached<<" expected="<<expected.reached<<" rng="<<random.state<<" expected="<<expectedRandom<<'\n';
                require(deviation<.001f&&s.state==expected.state&&s.reached==expected.reached&&random.state==expectedRandom,"Watto movement/state/RNG mismatch");
                error=std::max(error,deviation);++motions;
            }
            require(bool(row),"Truncated Watto fixture");
        }
        require(entries==512&&motions==1200,"Missing Watto behavior coverage");
        std::cout<<"PASS "<<entries<<" Watto entry/voice/RNG, "<<motions<<" original movement/state and "<<clipCases<<" clip settings; max error="<<error<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
