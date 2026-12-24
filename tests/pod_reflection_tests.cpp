// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_reflection.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc,char **argv){try{
    if(argc!=2)throw std::runtime_error("pod_reflection_tests fixture");
    std::ifstream in(argv[1]);unsigned present,f0,f1,debug,input,initial,expected,cases=0;int level;float ground;Vec3 p,want;
    while(in>>present>>f0>>f1>>debug>>level>>input>>ground>>initial>>p.x>>p.y>>p.z>>expected>>want.x>>want.y>>want.z){
        PodReflectionState state{bool(initial),p};updateOriginalPodReflection(state,present,f0,f1,ground,{debug,input,level});
        if(state.visible!=bool(expected)||state.translation.x!=want.x||state.translation.y!=want.y||state.translation.z!=want.z)
            throw std::runtime_error("Owned reflection update differs at case"+std::to_string(cases));
        const auto m=state.transform();
        if(m.m[0]!=1||m.m[5]!=1||m.m[10]!=-1||m.m[12]!=want.x||m.m[13]!=want.y||m.m[14]!=want.z)
            throw std::runtime_error("Reflection root basis/translation differs");
        ++cases;
    }
    if(cases!=4096)throw std::runtime_error("Missing reflection cases");
    std::cout<<"PASS4096owned reflection updates;visibility/debug/death gates,hidden/null retained translation and negative-Z root;exact floats\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
