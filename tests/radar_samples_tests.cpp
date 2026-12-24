// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_radar.hpp"
#include "racer_data.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const std::string &message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv){try{
    require(argc==2,"radar_samples_tests retail-fixture");std::ifstream input(argv[1]);int routes;input>>routes;require(routes==25,"Missing owned routes");
    unsigned checks=0,points=0;
    for(int r=0;r<routes;++r) {
        std::string hex;int cases;input>>hex>>cases;require(cases==16,"Invalid sampling fixture count");Bytes bytes;
        for(size_t i=0;i<hex.size();i+=2)bytes.data.push_back(uint8_t(std::stoul(hex.substr(i,2),nullptr,16)));
        const auto route=parseRoute(bytes);
        for(int c=0;c<cases;++c) {
            Vec3 center;float range,density;int variant;unsigned maximum,total;
            input>>center.x>>center.y>>center.z>>range>>density>>variant>>maximum>>total;
            std::vector<Vec3> expected(std::min(maximum,total));for(auto &p:expected)input>>p.x>>p.y;
            require(bool(input),"Truncated sampling fixture");const auto out=collectOriginalRadarSamples(route,center,range,density,variant,maximum);
            const auto prefix="route"+std::to_string(r)+" case"+std::to_string(c)+": ";
            require(out.total==total&&out.points.size()==expected.size(),prefix+"sampling count differs from retail actual="+std::to_string(out.total)+" expected="+std::to_string(total));
            for(size_t i=0;i<expected.size();++i)require(out.points[i].x==expected[i].x&&out.points[i].y==expected[i].y,
                prefix+"point"+std::to_string(i)+" differs from retail");
            points+=unsigned(expected.size());++checks;
        }
    }
    require(checks==400,"Incomplete sampling corpus");
    std::cout<<"PASS400actual retail radar sampling cases across25owned splines; "<<points<<" exact XY samples; capacity/total,near/far/density and variant exclusions\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
