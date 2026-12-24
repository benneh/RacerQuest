// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_radar.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const std::string &message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv){try{
    require(argc==2,"race_radar_tests retail-fixture");std::ifstream input(argv[1]);require(bool(input),"Missing radar fixture");
    unsigned checks=0,total=0;RadarInput in;
    while(input>>in.mode){
        input>>in.localPlayers>>in.planet>>in.track>>in.mirror;
        for(auto *p:{&in.viewPosition,&in.viewForward,&in.startPosition,&in.startSide})input>>p->x>>p->y>>p->z;
        input>>in.local>>in.alpha>>in.dt;size_t n;input>>n;require(n<=195,"Invalid track fixture count");in.trackPoints.resize(n);
        for(auto &p:in.trackPoints)input>>p.x>>p.y;
        input>>n;require(n<=20,"Invalid racer fixture count");in.racers.resize(n);
        for(auto &r:in.racers)input>>r.flags>>r.position.x>>r.position.y>>r.position.z;
        int mode,queries;float alpha;input>>mode>>alpha>>queries;float range=0,density=0;
        if(queries){int maximum;Vec3 center;input>>range>>maximum>>density>>center.x>>center.y>>center.z;require(maximum==170,"Retail point query capacity changed");}
        size_t count;input>>count;std::vector<RadarDot> dots(count);
        for(auto &d:dots){int x,y;input>>d.type>>x>>y;d.x=x;d.y=y;}
        require(bool(input),"Truncated radar fixture");const auto out=planOriginalRaceRadar(in);
        const auto prefix="case"+std::to_string(checks)+": ";
        require(out.mode==mode&&out.alpha==alpha,prefix+"mode/fade differs from retail");
        require(out.collect==bool(queries)&&out.range==range&&out.density==density,prefix+"sampling query differs from retail");
        require(out.dots.size()==dots.size(),prefix+"dot count differs from retail");
        for(size_t i=0;i<dots.size();++i)require(out.dots[i].type==dots[i].type&&out.dots[i].x==dots[i].x&&out.dots[i].y==dots[i].y,
            prefix+"dot"+std::to_string(i)+" actual="+std::to_string(out.dots[i].x)+","+std::to_string(out.dots[i].y)+" expected="+std::to_string(dots[i].x)+","+std::to_string(dots[i].y));
        total+=count;++checks;
    }
    require(input.eof()&&checks==800,"Incomplete radar corpus");
    std::cout<<"PASS "<<checks<<" retail radar projection/mode/fade/query cases; "<<total<<" ordered dots. Spline sampling,artwork and live VR integration excluded\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
