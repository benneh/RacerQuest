// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc,char **argv) {
    try {
        if(argc!=2)throw std::runtime_error("frontend_layout_tests original-fixtures");
        std::ifstream input(argv[1]);
        if(!input)throw std::runtime_error("Missing original layout fixtures");
        unsigned track,model,random,alpha,count=0;float transition,worst=0;
        while(input>>track>>model>>transition>>random>>alpha) {
            if(frontendTrackPreviewAlpha(random)!=alpha)
                throw std::runtime_error("Original hologram alpha mismatch");
            if(frontendTrackPreview(track).model!=model)
                throw std::runtime_error("Wrong original track preview model");
            Mat4 camera,expected;Vec3 target;
            for(auto &v:camera.m)input>>v;
            input>>target.x>>target.y>>target.z;
            for(auto &v:expected.m)input>>v;
            if(!input)throw std::runtime_error("Truncated original layout fixture");
            const auto actual=frontendTrackPreviewTransform(track,camera,target,transition);
            for(unsigned i=0;i<16;++i) {
                const float error=std::abs(actual.m[i]-expected.m[i]);
                worst=std::max(worst,error);
                const float tolerance=i>=12? .00005f : .000002f;
                if(!std::isfinite(actual.m[i]) || error>tolerance)
                    throw std::runtime_error("Original layout mismatch: track "+std::to_string(track)+
                        " element "+std::to_string(i)+" error "+std::to_string(error));
            }
            ++count;
        }
        if(count!=400)throw std::runtime_error("Incomplete track layout coverage");
        bool rejected=false;
        try { frontendTrackPreview(25); } catch(const std::out_of_range &) { rejected=true; }
        if(!rejected)throw std::runtime_error("Invalid original track accepted");
        std::cout<<"PASS "<<count<<" original-executable track layouts; worst element error "<<worst<<'\n';
        return 0;
    } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
