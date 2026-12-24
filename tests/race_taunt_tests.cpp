// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_taunt.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static bool same(float a,float b){return std::memcmp(&a,&b,sizeof(a))==0;}
int main(int argc,char **argv){try{
    require(argc==2,"race_taunt_tests retail-fixture");std::ifstream in(argv[1]);require(bool(in),"Missing player-taunt fixture");
    unsigned checks=0,taunts=0,flames=0,pilot;uint32_t flags0,flags1;
    while(in>>pilot>>flags0>>flags1){
        int request,has,failed,hasAfter,fired,spawned;uint32_t seed,seedAfter;float timer,timerAfter;Vec3 position;
        in>>request>>seed>>has>>failed>>timer>>position.x>>position.y>>position.z>>seedAfter>>timerAfter>>hasAfter>>fired>>spawned;
        float pitches[2]{};std::array<int,5> candidates{};
        if(spawned)in>>pitches[0]>>pitches[1];if(fired)for(auto &v:candidates)in>>v;
        require(bool(in),"Truncated player-taunt fixture");OriginalRandom random{seed};
        const auto plan=originalRaceTaunt(flags0,flags1,pilot,request!=0,has!=0,timer,position,random);
        require(plan.fired==bool(fired)&&plan.flame.requested==bool(spawned)&&random.state==seedAfter&&same(timer,timerAfter),"Race-taunt gates,flame ordering,timer or RNG differs from retail");
        if(fired){require(plan.candidates==candidates,"Race-taunt voice candidates differ from retail");++taunts;}
        if(spawned){for(unsigned i=0;i<2;++i)require(same(plan.flame.sounds[i].pitch,pitches[i]),"Coupled flame/taunt pitch differs from retail");++flames;}
        require((spawned?!failed:has)==hasAfter,"Simulated flame allocation/handle outcome differs from retail");
        ++checks;
    }
    require(in.eof()&&checks==2000&&taunts>0&&flames>0,"Incomplete retail player-taunt corpus");
    std::cout<<"PASS "<<checks<<" retail player-taunt cases; "<<taunts<<" voice candidate dispatches and "<<flames<<" ordered flame attempts; voice-bank playback,actual pool allocation and Touch input excluded\n";return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
