// SPDX-License-Identifier: AGPL-3.0-or-later
#include "flame_attack.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static bool same(float a,float b){return std::memcmp(&a,&b,sizeof(a))==0;}
int main(int argc,char **argv){try{
    require(argc==2,"flame_attack_tests retail-fixture");std::ifstream input(argv[1]);
    require(bool(input),"Missing retail flame fixture");
    unsigned checks=0,spawned=0;uint32_t flags,seed,expectedSeed;int existing,requested;
    float timer,expectedTimer;Vec3 position;
    while(input>>flags>>existing>>seed>>timer>>position.x>>position.y>>position.z>>expectedTimer>>expectedSeed>>requested){
        OriginalRandom random{seed};const auto result=originalFlameAttackSpawn(flags,existing!=0,timer,position,random);
        require(result.requested==bool(requested)&&random.state==expectedSeed&&same(timer,expectedTimer),"Flame spawn guard,timer or RNG mismatch");
        if(requested){
            float pitch[2];input>>pitch[0]>>pitch[1];require(bool(input),"Truncated retail sound fixture");
            require(same(result.position.x,position.x)&&same(result.position.y,position.y)&&same(result.position.z,position.z),"Flame spawn moved its captured position");
            require(result.smokeType==8&&result.smokeFlags==0&&result.lifetime==8&&result.scale==2,"Flame smoke request mismatch");
            for(unsigned i=0;i<2;++i){const auto &sound=result.sounds[i];
                if(!same(sound.pitch,pitch[i]))std::cerr<<"case="<<checks<<" side="<<i<<" pitch native="<<std::hexfloat<<sound.pitch<<" retail="<<pitch[i]<<std::defaultfloat<<'\n';
                require(sound.sound==135+int(i)&&sound.priority==6+int(i)&&same(sound.pitch,pitch[i])&&sound.volume==1&&sound.parameter==0&&sound.flags==1&&sound.minimumDistance==50&&sound.maximumDistance==500,"Flame spatial sound parameters mismatch");}
            ++spawned;
        }
        ++checks;
    }
    require(input.eof()&&checks==1200&&spawned==240,"Incomplete retail flame corpus");
    std::cout<<"PASS "<<checks<<" retail flame-spawn guard/timer/RNG cases; "<<spawned<<" exact ordered sound pairs and smoke requests; caller gates,allocation/ownership,lifetime,contacts and live integration excluded\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
