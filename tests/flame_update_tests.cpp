// SPDX-License-Identifier: AGPL-3.0-or-later
#include "flame_attack.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static void vector(std::istream &in,Vec3 &v){in>>v.x>>v.y>>v.z;}
static void equalVector(Vec3 actual,Vec3 expected){require(length(actual-expected)<.00004f,"Flame attachment/query geometry differs from retail");}
int main(int argc,char **argv){try{
    require(argc==2,"flame_update_tests retail-fixture");std::ifstream in(argv[1]);require(bool(in),"Missing retail flame update fixture");
    unsigned checks=0,updates=0,ignitions=0;
    FlameAttackUpdateInput input;
    while(in>>input.flags0>>input.flags1){
        int present,detailed;uint32_t seed;unsigned count;
        in>>present>>input.smokeType>>input.lifetime>>detailed>>seed;
        input.hasFlame=present!=0;input.detailed=detailed!=0;
        for(auto &v:input.body.m)in>>v;for(auto &v:input.engine.m)in>>v;
        in>>count;require(count<=2,"Invalid fixture target count");
        std::vector<FlameAttackTarget> targets(count);std::array<int,2> ids{};
        std::array<std::array<uint32_t,6>,2> status{};
        for(unsigned i=0;i<count;++i){in>>ids[i]>>targets[i].flags0>>targets[i].flags1;vector(in,targets[i].forward);targets[i].self=ids[i]==-1;for(auto &v:status[i])in>>v;}
        uint32_t expectedSeed;float expectedLife;int attached;in>>expectedSeed>>expectedLife>>attached;
        Vec3 position,velocity,query;
        if(attached){vector(in,position);vector(in,velocity);vector(in,query);}
        unsigned expectedCount;in>>expectedCount;
        std::vector<std::array<uint32_t,3>> expected(expectedCount);
        for(auto &event:expected)for(auto &v:event)in>>v;
        require(bool(in),"Truncated flame update fixture");
        OriginalRandom random{seed};const auto result=updateOriginalFlameAttack(input,targets,random);
        require(result.attached==bool(attached)&&random.state==expectedSeed,"Flame update guard or RNG differs from retail");
        require((result.cancel?0.f:input.lifetime)==expectedLife,"Flame cancellation differs from retail");
        if(attached){equalVector(result.position,position);equalVector(result.velocity,velocity);equalVector(result.queryPosition,query);++updates;}
        std::vector<std::array<uint32_t,3>> actual;
        for(unsigned i=0;i<count;++i)if(result.ignitedParts[i]>=0){
            const auto part=unsigned(result.ignitedParts[i]);require(ids[i]>=0&&part<6,"Flame ignited itself or an invalid engine part");
            actual.push_back({unsigned(ids[i]),part,status[i][part]|8u});
        }
        require(actual==expected,"Flame target filter,part orientation or status write differs from retail");
        ignitions+=unsigned(actual.size());++checks;
    }
    require(in.eof()&&checks==1600&&updates==747&&ignitions==73,"Incomplete retail flame update coverage");
    std::cout<<"PASS "<<checks<<" retail flame update cases; "<<updates<<" attachment/query updates and "<<ignitions<<" ordered ignition writes; nearest selection and live integration excluded\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
