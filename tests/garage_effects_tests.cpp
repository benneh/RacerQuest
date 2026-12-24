// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_effects.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static void read(std::istream &in,Vec3 &p){in>>p.x>>p.y>>p.z;}
int main(int argc,char **argv) {
    try {
        require(argc==3,"garage_effects_tests executable oracle");const auto meta=readGarageEffectMetadata(argv[1]);std::ifstream input(argv[2]);GarageWorkEffects state;
        unsigned cases=0,sparks=0;float worst=0;
        while(input.peek()!=EOF) {
            unsigned count;OriginalRandom random;uint32_t expectedRandom;FrontendCamera camera;std::array<Vec3,4> positions;std::array<float,4> clocks;TerrainLight light;
            input>>count>>random.state;read(input,camera.eye);read(input,camera.target);
            for(unsigned i=0;i<4;++i){read(input,positions[i]);input>>clocks[i];}input>>expectedRandom;read(input,light.ambient);read(input,light.colour);read(input,light.direction);
            state.advance(meta,count,positions,clocks,camera,random);
            require(random.state==expectedRandom,"Original welding RNG differs");
            require(length(state.light.ambient-light.ambient)<.0001f&&length(state.light.colour-light.colour)==0&&length(state.light.direction-light.direction)==0,"Original welding light differs");
            for(unsigned kind=0;kind<3;++kind)for(unsigned i=0;i<4;++i) {
                int visible;Mat4 expected;input>>visible;for(auto &v:expected.m)input>>v;
                const auto &e=state.workers[i];const bool shown=kind==0?e.sparkVisible:kind==1?e.auxiliaryVisible:e.groundVisible;
                const auto &actual=kind==0?e.spark:kind==1?e.auxiliary:e.ground;
                if(shown!=bool(visible))std::cerr<<"Case "<<cases<<" kind "<<kind<<" worker "<<i<<" visible="<<shown<<" expected="<<visible<<'\n';
                require(shown==bool(visible),"Original welding/shadow visibility differs");
                for(unsigned n=0;n<16;++n)worst=std::max(worst,std::abs(actual.m[n]-expected.m[n]));
                if(worst>.0002f)std::cerr<<"Case "<<cases<<" matrix error="<<worst<<'\n';
                require(worst<.0002f,"Original welding/shadow matrix differs");if(kind==0)sparks+=shown;
            }
            require(bool(input),"Truncated welding fixture");++cases;input>>std::ws;
        }
        require(cases==600&&sparks>100,"Incomplete garage welding fixture");
        std::cout<<"PASS "<<cases<<" original welding/shadow/light frames, retained gate state and RNG; "<<sparks<<" visible spark instances; matrix error="<<worst<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
