// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_radar_art.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const std::string &message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv){try{
    require(argc==6,"radar_art_tests executable spriteBlock glyph-fixture output.ppm background-fixture");
    const auto art=loadOriginalRadarArtwork(argv[1],argv[2]);std::ifstream input(argv[3]);require(bool(input),"Missing radar draw fixture");
    bool paused;unsigned seed,checks=0,total=0;
    while(input>>paused>>seed) {
        float alpha;size_t count;input>>alpha>>count;std::vector<RadarDot> dots(count);
        for(auto &d:dots){int x,y;input>>d.type>>x>>y;d.x=x;d.y=y;}
        unsigned expectedSeed,remaining;size_t quads;input>>expectedSeed>>remaining>>quads;
        std::vector<std::array<int,13>> expected(quads);for(auto &q:expected)for(auto &v:q)input>>v;
        require(bool(input),"Truncated radar draw fixture");OriginalRandom rng{seed};const auto actual=originalRadarGlyphs(art,dots,alpha,paused,rng);
        const auto prefix="case"+std::to_string(checks)+": ";
        require(rng.state==expectedSeed&&remaining==0&&actual.size()==quads,prefix+"RNG/queue differs from retail");
        for(size_t i=0;i<actual.size();++i){const auto &q=actual[i];const std::array<int,13> fields{q.x,q.y,q.offsetX,q.offsetY,q.width,q.height,q.u,q.v,q.flags,q.colour[0],q.colour[1],q.colour[2],q.colour[3]};require(fields==expected[i],prefix+"quad/color"+std::to_string(i)+" differs from retail");}
        if(checks==23){const auto image=renderOriginalRadar(art,actual,alpha);std::ofstream out(argv[4],std::ios::binary);out<<"P6\n"<<image.width<<' '<<image.height<<"\n255\n";for(size_t i=0;i<image.rgba.size();i+=4)out.write((const char*)&image.rgba[i],3);}
        total+=unsigned(quads);++checks;
    }
    require(checks==800&&input.eof(),"Incomplete radar draw corpus");
    require(art.background.width==4&&art.background.height==16,"Unexpected radar background dimensions");
    std::ifstream backgrounds(argv[5]);float alpha;unsigned backgroundChecks=0;
    while(backgrounds>>alpha){int visible,x,y,r,g,b,a;float sx,sy;backgrounds>>visible>>x>>y>>sx>>sy>>r>>g>>b>>a;
        const auto actual=originalRadarBackground(alpha);
        require(bool(backgrounds)&&actual.visible==bool(visible)&&actual.x==x&&actual.y==y&&actual.sx==sx&&actual.sy==sy&&actual.colour==std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)},"Radar background dispatch differs from retail");++backgroundChecks;}
    require(backgroundChecks==100&&backgrounds.eof(),"Incomplete background corpus");
    std::cout<<"PASS800retail marker-dispatch cases; "<<total<<" exact original-font quads/colors,RNG and pause behavior;CPU raster uses original glyphs/background,not final retail GPU pixel equivalence\n";return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
