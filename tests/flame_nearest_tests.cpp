// SPDX-License-Identifier: AGPL-3.0-or-later
#include "flame_attack.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv){try{
    require(argc==2,"flame_nearest_tests retail-fixture");std::ifstream in(argv[1]);require(bool(in),"Missing flame nearest fixture");
    unsigned checks=0,count;
    while(in>>count){
        Vec3 query;in>>query.x>>query.y>>query.z;require(count<=12,"Invalid query roster fixture");
        std::vector<FlameQueryObject> objects(count);
        for(auto &object:objects){int disabled;in>>object.position.x>>object.position.y>>object.position.z>>disabled;object.disabled=disabled!=0;}
        FlameTargetSelection expected;in>>expected.count;require(expected.count<=2,"Invalid expected query count");
        for(unsigned i=0;i<expected.count;++i)in>>expected.indices[i]>>expected.squaredDistances[i];
        require(bool(in),"Truncated nearest fixture");const auto actual=selectOriginalFlameTargets(objects,query);
        require(actual.count==expected.count,"Flame nearest radius/disabled filtering differs from retail");
        for(unsigned i=0;i<actual.count;++i)require(actual.indices[i]==expected.indices[i]&&std::memcmp(&actual.squaredDistances[i],&expected.squaredDistances[i],sizeof(float))==0,"Flame nearest order or distance differs from retail");
        ++checks;
    }
    require(in.eof()&&checks==1200,"Incomplete nearest-two corpus");
    std::cout<<"PASS "<<checks<<" retail nearest-two flame queries; empty rosters,disabled objects,strict radius,equal-distance storage order and exact distances\n";return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
