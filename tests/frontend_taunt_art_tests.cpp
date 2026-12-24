// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_taunt.hpp"
#include "physics.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
int main(int argc,char **argv) {
    try {
        require(argc==5,"frontend_taunt_art_tests executable glyphs clips captions");const auto fonts=readFrontendFonts(argv[1]);const auto labels=readFrontendTauntLines(argv[1]);
        std::ifstream input(argv[2]);unsigned entries=0,quads=0;std::string header;
        while(std::getline(input,header)) {
            if(!header.empty()&&header.back()=='\r')header.pop_back();
            const auto split=header.find('|');require(split!=std::string::npos,"Malformed taunt entry fixture");std::istringstream fields(header.substr(0,split));unsigned pilot,count;int r,g,b;fields>>pilot>>r>>g>>b>>count;
            require(labels.at(pilot)==header.substr(split+1),"Original taunt text differs");const auto actual=frontendTauntGlyphs(fonts,labels[pilot],b!=0);
            require(actual.size()==count,"Original taunt glyph count differs");
            for(unsigned n=0;n<count;++n) {
                uint32_t font;int q[9];std::array<unsigned,4> colour;input>>font;for(auto &v:q)input>>v;for(auto &v:colour)input>>v;
                const auto &a=actual[n];
                if(a.x!=q[0]||a.y!=q[1])std::cerr<<"Entry "<<pilot<<" glyph "<<n<<" xy "<<a.x<<','<<a.y<<" expected "<<q[0]<<','<<q[1]<<'\n';
                require(font==0x4bf980&&a.font==4&&a.x==q[0]&&a.y==q[1]&&a.offsetX==q[2]&&a.offsetY==q[3]&&a.width==q[4]&&a.height==q[5]&&a.u==q[6]&&a.v==q[7]&&a.flags==q[8],"Original taunt glyph geometry differs");
                for(unsigned c=0;c<4;++c)require(a.colour[c]==colour[c],"Original taunt outline/foreground colour differs");
            }
            require(bool(input),"Truncated taunt glyph fixture");input>>std::ws;++entries;quads+=count;
            const auto caption=renderFrontendTauntCaption(fonts,actual);require(caption.texture.width>0&&caption.texture.height>0,"Empty cached caption");
        }
        require(entries==46&&quads>12000,"Incomplete taunt glyph fixture");std::ifstream clips(argv[3]);unsigned slot,clip,count=0;float speed,outSpeed,time,start,end,blend,transition;int loop;
        while(clips>>slot>>speed>>clip>>outSpeed>>time>>start>>end>>loop>>blend>>transition) {
            ShopPilotState s;s.speed=speed;OriginalRandom random;require(frontendShopPilotEntry(s,24,random,{}),"Speaking animation did not restart");
            const auto p=readShopPilotClips(argv[1],0).at(s.clip);
            require(s.clip==int(clip)&&s.speed==outSpeed&&p.start==time&&p.start==start&&p.end==end&&s.loop==bool(loop)&&s.loopTransition==blend&&p.transition==transition,"Original taunt speaking animation differs");++count;
        }
        require(count==8,"Incomplete speaking clip fixture");
        std::ifstream captions(argv[4]);unsigned pilot,rival;int x,y,width,height;uint64_t expected;count=0;
        while(captions>>pilot>>rival>>x>>y>>width>>height>>expected) {
            const auto image=renderFrontendTauntCaption(fonts,frontendTauntGlyphs(fonts,labels.at(pilot),rival));
            uint64_t hash=14695981039346656037ull;for(const auto v:image.texture.rgba){hash^=v;hash*=1099511628211ull;}
            require(image.x==x&&image.y==y&&image.texture.width==width&&image.texture.height==height&&hash==expected,"Independent caption raster differs");++count;
        }
        require(count==46,"Incomplete caption raster fixture");
        std::cout<<"PASS 23 original taunt strings,46styled entries,"<<quads<<" exact outline/foreground glyph commands,8speaking clip settings and46independent caption rasters\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
