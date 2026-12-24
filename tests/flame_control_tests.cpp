// SPDX-License-Identifier: AGPL-3.0-or-later
#include "flame_attack.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv){try{
    require(argc==2,"flame_control_tests retail-fixture");std::ifstream in(argv[1]);require(bool(in),"Missing AI flame control fixture");
    unsigned checks=0,requests=0;FlameAiInput input;
    while(in>>input.flags0>>input.pilot>>input.speed>>input.completedLaps){
        float time,timer,expectedTimer;int hasFlame,disabled;double dt;unsigned count,expected;
        in>>time>>timer>>hasFlame>>dt>>input.side.x>>input.side.y>>input.side.z>>input.position.x>>input.position.y>>input.position.z>>disabled>>count;
        require(count<=3,"Invalid flame AI peer count");std::vector<FlameQueryObject> objects(count+1);
        objects[0]={input.position,disabled!=0};
        for(unsigned i=1;i<objects.size();++i){in>>objects[i].position.x>>objects[i].position.y>>objects[i].position.z>>disabled;objects[i].disabled=disabled!=0;}
        in>>expected>>expectedTimer;require(bool(in),"Truncated AI flame fixture");
        const auto actual=originalAiFlameRequests(input,objects,0);
        const float next=advanceOriginalFlameTimer(timer,time,hasFlame!=0,dt);
        require(actual==expected,"AI flame eligibility,nearest query or side test differs from retail");
        require(std::memcmp(&next,&expectedTimer,sizeof(float))==0,"Flame timer advancement differs from retail");
        requests+=actual;++checks;
    }
    require(in.eof()&&checks==1600&&requests==44,"Incomplete AI flame control corpus");
    std::cout<<"PASS "<<checks<<" retail AI-flame/timer fragment cases; "<<requests<<" exact requests; whole-F0 entry gates,real spawn side effects and live integration excluded\n";return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
