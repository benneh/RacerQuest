// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc,char **argv) {
    try {
        if(argc!=3)throw std::runtime_error("frontend_planet_tests transform-fixtures init-fixtures");
        std::ifstream in(argv[1]);if(!in)throw std::runtime_error("Missing planet fixtures");
        unsigned planet,model,count=0;float dt,transition,worst=0;
        auto check=[&](float actual,float expected,float tolerance) {
            const float error=std::abs(actual-expected);worst=std::max(worst,error);
            if(!std::isfinite(actual)||error>tolerance)
                throw std::runtime_error("Planet fixture "+std::to_string(count)+" mismatch "+
                    std::to_string(actual)+" != "+std::to_string(expected));
        };
        while(in>>planet>>model>>dt>>transition) {
            if(frontendPlanetModel(planet)!=model)throw std::runtime_error("Wrong original planet model");
            FrontendPlanetState s,expected;std::array<FrontendMoonState,3> moons;
            in>>s.tilt>>s.spin>>s.speed>>s.unusedAngle>>s.unusedSpeed;
            for(auto &m:moons)in>>m.radius.x>>m.radius.y>>m.radius.z>>m.angle>>m.speed>>m.scale;
            Mat4 camera,holo;for(auto &v:camera.m)in>>v;for(auto &v:holo.m)in>>v;
            in>>expected.tilt>>expected.spin>>expected.speed>>expected.unusedAngle>>expected.unusedSpeed;
            updateFrontendPlanet(s,dt);
            check(s.spin,expected.spin,.00004f);check(s.unusedAngle,expected.unusedAngle,.00004f);
            for(auto &m:moons) {float angle;in>>angle;updateFrontendMoon(m,dt);check(m.angle,angle,.00004f);}
            std::array<Mat4,4> actual;
            actual[0]=frontendPlanetTransform(planet,s,camera,holo,{60,-375,30},transition,18.47f);
            for(unsigned i=0;i<3;++i)actual[i+1]=frontendMoonTransform(s,moons[i],camera,holo,{60,-375,30},transition);
            for(const auto &matrix:actual)for(unsigned i=0;i<16;++i) {
                float value;in>>value;check(matrix.m[i],value,i>=12?.0001f:.00002f);
            }
            if(!in)throw std::runtime_error("Truncated planet fixture");++count;
        }
        if(count!=192)throw std::runtime_error("Incomplete planet coverage");
        std::ifstream initial(argv[2]);unsigned randomCount,initialCases=0;
        if(!initial)throw std::runtime_error("Missing initialization fixtures");
        while(initial>>randomCount) {
            std::vector<uint32_t> values(randomCount);for(auto &v:values)initial>>v;
            unsigned index=0;
            const auto system=initializeFrontendPlanets([&](){return values.at(index++);});
            if(index!=randomCount)throw std::runtime_error("Original random consumption differs");
            for(unsigned p=0;p<8;++p) {
                int first,last;initial>>first>>last;
                if(system.moonRanges[p]!=std::array<int,2>{first,last})throw std::runtime_error("Original moon range mismatch");
                const auto &s=system.planets[p];
                for(float actual:{s.tilt,s.spin,s.speed,s.unusedAngle,s.unusedSpeed}) {
                    float expected;initial>>expected;check(actual,expected,.00004f);
                }
            }
            for(const auto &s:system.moons)
                for(float actual:{s.radius.x,s.radius.y,s.radius.z,s.angle,s.speed,s.scale}) {
                    float expected;initial>>expected;check(actual,expected,.00004f);
                }
            if(!initial)throw std::runtime_error("Truncated initialization fixture");++initialCases;
        }
        if(initialCases!=18)throw std::runtime_error("Incomplete initialization coverage");
        std::cout<<"PASS "<<count<<" original planet/orbit sequences, "<<count*4<<" transforms; worst error "<<worst<<'\n';
        std::cout<<"PASS "<<initialCases<<" original randomized initializations and exact RNG consumption\n";
        return 0;
    } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
