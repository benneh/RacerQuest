// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc,char **argv) {
    try {
        if(argc!=3)throw std::runtime_error("frontend_screen_tests original-executable fixtures");
        const auto cameras=readFrontendCameras(argv[1]);
        std::ifstream in(argv[2]);if(!in)throw std::runtime_error("Missing original screen fixtures");
        unsigned previous,screen,count=0;
        while(in>>previous>>screen) {
            FrontendScreenSetup expected;FrontendCamera camera;
            in>>expected.room>>expected.camera>>expected.transition;
            for(auto &flag:expected.previewFlags)in>>flag;
            in>>camera.eye.x>>camera.eye.y>>camera.eye.z>>camera.target.x>>camera.target.y>>camera.target.z;
            if(!in)throw std::runtime_error("Truncated screen fixture");
            const auto actual=setupFrontendScreen(FrontendScreen(screen),FrontendScreen(previous));
            if(actual.room!=expected.room||actual.camera!=expected.camera||
               actual.transition!=expected.transition||actual.previewFlags!=expected.previewFlags||
               length(cameras.at(actual.camera).eye-camera.eye)>1e-5f||
               length(cameras.at(actual.camera).target-camera.target)>1e-5f)
                throw std::runtime_error("Original screen setup mismatch");
            ++count;
        }
        if(count!=25)throw std::runtime_error("Incomplete screen setup coverage");
        std::cout<<"PASS 25 original screen setup transitions and authored camera placements\n";
        return 0;
    } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
