// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_font.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_horizontal_axis_tests spriteBlock axisFixture pageFixture");
        const auto art=loadFrontendHorizontalAxis(argv[1]);const auto block=Bytes::read(argv[1]);
        std::ifstream input(argv[2]);char marker;unsigned bindings=0,cases=0,requests=0;float worst=0;
        while(input>>marker) {
            if(marker=='I') {
                unsigned slot,asset,flags;input>>slot>>asset>>flags;
                const unsigned ids[]{83,85,82,83,85,82,84};
                require(slot==170+bindings&&asset==ids[bindings]&&flags==(0x8000u|(slot>=173&&slot<=175?4u:0u)),"Owned axis sprite binding/flags differ");++bindings;continue;
            }
            require(marker=='C',"Missing horizontal axis case");int y;float la,ra,dt,expectedL,expectedR;unsigned available,held,count;
            input>>y>>la>>ra>>dt>>available>>held>>expectedL>>expectedR>>count;
            FrontendHorizontalAxis axis;axis.leftAlpha=la;axis.rightAlpha=ra;axis.advance(available&1,available&2,dt);
            worst=std::max({worst,std::abs(axis.leftAlpha-expectedL),std::abs(axis.rightAlpha-expectedR)});
            const auto draws=axis.draws(y,held&1,held&2);require(draws.size()==count,"Owned horizontal axis sprite count differs");
            for(const auto &draw:draws) {
                unsigned slot;int x,y,r,g,b,a;float sx,sy;input>>marker>>slot>>x>>y>>sx>>sy>>r>>g>>b>>a;
                require(bool(input)&&marker=='D'&&draw.slot==slot&&draw.sprite==slot-170&&draw.x==x&&draw.y==y&&draw.sx==sx&&draw.sy==sy&&draw.colour==std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)},"Owned axis position/scale/colour differs");++requests;
            }++cases;
        }
        require(bindings==7&&cases==4800&&requests==28800&&worst<.00005f,"Incomplete or mismatched horizontal axis frames");
        std::ifstream pages(argv[3]);unsigned orientations=0,quads=0,pixels=0;
        while(pages>>marker) {
            unsigned sprite,flip,width,height,count;pages>>sprite>>flip>>width>>height>>count;
            require(marker=='F'&&bool(pages),"Missing axis page case");const auto asset=block.asset(sprite,1,0);
            const unsigned slot=sprite==83?(flip?3:0):sprite==85?(flip?4:1):sprite==82?(flip?5:2):6;
            const auto &image=art.sprites[slot];require(image.width==int(width)&&image.height==int(height),"Axis sprite dimensions differ");
            for(unsigned page=0;page<count;++page) {
                unsigned index;int right,bottom,left,top;float u,v;pages>>marker>>index>>right>>bottom>>left>>top>>u>>v;
                const unsigned pw=asset.u16(20+page*8),ph=asset.u16(22+page*8),offset=asset.u32(24+page*8),stride=((pw+15)&~15u)/2;
                require(bool(pages)&&marker=='Q'&&page==index&&std::abs(right-left)==int(pw)&&bottom-top==int(ph)&&u==pw-.5f&&v==ph-.5f,"Original axis page quad differs");
                if(!(sprite==84&&flip))for(unsigned y=0;y<ph;++y)for(unsigned x=0;x<pw;++x) {
                    const auto packed=asset.u8(offset+(ph-1-y)*stride+x/2);const unsigned alpha=((x&1)?packed&15:packed>>4)*17;
                    const int px=flip?left-1-int(x):left+int(x);const auto *p=&image.rgba[((top+y)*width+px)*4];
                    require(p[0]==255&&p[1]==255&&p[2]==255&&p[3]==alpha,"Owned saturated/mirrored axis page pixels differ");++pixels;
                }++quads;
            }++orientations;
        }
        require(orientations==8&&quads==14&&pixels>5000,"Incomplete axis page orientation coverage");
        require(FrontendHorizontalAxis{}.draws(38).size()==5,"Inactive course details advertised held arrow");
        std::cout<<"PASS4800original horizontal-axis frames,28800sprite requests,7asset/flag bindings,8orientations/14page quads,"<<pixels<<"saturated/flip pixel comparisons;maximum alpha error="<<worst<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
