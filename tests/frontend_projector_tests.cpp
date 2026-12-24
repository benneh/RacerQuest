// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc,char **argv) {
    try {
        if(argc!=5)throw std::runtime_error("frontend_projector_tests fixtures root-fixture executable assets");
        std::ifstream in(argv[1]);if(!in)throw std::runtime_error("Missing projector fixtures");
        FrontendProjectorInput input;input.present.fill(true);
        unsigned count=0;float worst=0;
        auto check=[&](float actual,float expected) {
            const float error=std::abs(actual-expected);worst=std::max(worst,error);
            if(error>.0001f)throw std::runtime_error("Projector case "+std::to_string(count)+" "+std::to_string(actual)+" != "+std::to_string(expected));
        };
        auto vec=[&](Vec3 &v){in>>v.x>>v.y>>v.z;};
        while(in>>input.transition>>input.primary>>input.secondary>>input.extra) {
            float dt,angle,expected;uint32_t random;in>>dt>>angle>>random;
            for(auto &v:input.rest)vec(v);vec(input.eye);vec(input.target);
            auto frame=updateFrontendProjector(angle,input,dt,[&](){return random;});
            in>>expected;check(angle,expected);
            for(auto v:{frame.light.ambient,frame.light.colour,frame.light.direction})for(float value:{v.x,v.y,v.z}){in>>expected;check(value,expected);}
            for(unsigned node:{2,8,4,5})for(float value:frame.transforms[node].m){in>>expected;check(value,expected);}
            for(unsigned node:{2,8,6,7}) {
                bool visible;int alpha;in>>visible>>alpha;
                if(!frame.visibilityChanged[node]||frame.visible[node]!=visible||frame.alpha[node]!=alpha||frame.scroll[node]!=(alpha>=0))
                    throw std::runtime_error("Projector visibility/colour mismatch");
            }
            if(!in)throw std::runtime_error("Truncated projector fixture");++count;
        }
        if(count!=96)throw std::runtime_error("Incomplete projector fixtures");
        auto models=Bytes::read(std::string(argv[4])+"/out_modelblock.bin");
        auto textures=Bytes::read(std::string(argv[4])+"/out_textureblock.bin");
        auto projector=loadFrontendProjector(models.asset(175,2,1),textures,readFrontendCameras(argv[3])[36]);
        std::ifstream root(argv[2]);if(!root)throw std::runtime_error("Missing original root fixture");
        bool checked=false;
        for(const auto &node:projector.geometry.transformNodes)if(node.source==projector.headers[0]) {
            for(float value:node.local.m) {float expected;root>>expected;if(!root)throw std::runtime_error("Truncated root fixture");check(value,expected);}
            checked=true;
        }
        if(!checked)throw std::runtime_error("No original projector root");
        for(const auto &mesh:projector.geometry.meshes)if(mesh.transformNode<0)
            throw std::runtime_error("Runtime-controlled projector lost its transform binding");
        projector.input.primary=true;projector.input.secondary=true;projector.input.extra=1;
        projector.update(0,[](){return 0u;});
        const auto hidden=std::count(projector.meshVisible.begin(),projector.meshVisible.end(),false);
        projector.input.transition=1;projector.update(1.f/120,[](){return 0x7fffffffu;});
        if(!hidden||std::count(projector.meshVisible.begin(),projector.meshVisible.end(),false)>=hidden)
            throw std::runtime_error("Projector display visibility did not change");
        for(const auto &matrix:projector.meshTransforms)for(float value:matrix.m)
            if(!std::isfinite(value))throw std::runtime_error("Invalid assembled projector transform");
        std::cout<<"PASS "<<count<<" original projector transforms, light, visibility and colour cases; worst error "<<worst<<'\n';return 0;
    } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
