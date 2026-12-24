// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc,char **argv) {
    try {
        if(argc!=2)throw std::runtime_error("frontend_camera_tests fixtures");
        std::ifstream in(argv[1]);if(!in)throw std::runtime_error("Missing original camera fixtures");
        unsigned count=0;float worst=0;FrontendCameraContext context;
        while(in>>context.screen>>context.pendingScreen>>context.fadeState>>context.inspectTime) {
            float dt,speed,carried,expectedSpeed;Vec3 target,start,position,expected;int arrived;
            auto vec=[&](Vec3 &v){in>>v.x>>v.y>>v.z;};
            in>>dt>>speed;vec(target);vec(start);vec(position);in>>carried>>arrived;vec(expected);in>>expectedSpeed;
            if(!in)throw std::runtime_error("Truncated camera fixture");
            const bool actual=stepFrontendCamera(context,dt,speed,target,start,position,carried);
            const float error=std::max(length(position-expected),std::abs(carried-expectedSpeed));
            worst=std::max(worst,error);
            if(actual!=bool(arrived)||error>.002f)
                throw std::runtime_error("Camera mismatch case "+std::to_string(count)+" error "+std::to_string(error));
            ++count;
        }
        if(count!=768)throw std::runtime_error("Incomplete camera fixtures");
        // Focus semantics: a retarget without a new screen preserves a pending
        // transition; preserveStart keeps the original move's start snapshot.
        std::array<FrontendCamera,40> cameras{};cameras[36]={{0,0,0},{0,10,0}};cameras[37]={{0,4,0},{0,20,0}};
        FrontendCameraMove move;move.current=cameras[36];move.focus(cameras,37,3);
        const auto initial=move.start;
        move.current.eye={0,2,0};move.focus(cameras,36,-1,true);
        if(move.pendingScreen!=3||length(move.start.eye-initial.eye)>0||move.camera!=36)
            throw std::runtime_error("Focus state lost");
        move.pendingScreen=-1;
        for(unsigned i=0;i<500&&move.moving;++i)move.advance({},1.f/120);
        if(move.moving||length(move.current.eye-cameras[36].eye)>0||length(move.current.target-cameras[36].target)>0)
            throw std::runtime_error("Camera did not settle");
        std::cout<<"PASS "<<count<<" original camera steps; focus/settling checks; worst error "<<worst<<'\n';
        return 0;
    } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
