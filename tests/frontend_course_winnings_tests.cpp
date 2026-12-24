// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_course_options.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_course_winnings_tests executable fixture outputDirectory");
        const auto labels=readFrontendCourseWinningsLabels(argv[1]);const auto fonts=readFrontendFonts(argv[1]);
        std::ifstream fixture(argv[2]);char kind;unsigned cases=0,total=0,images=0;
        while(fixture>>kind) {
            require(kind=='C',"Missing winnings case header");unsigned purse,circuit,places,selected,count;float phase;
            fixture>>purse>>circuit>>places>>selected>>phase>>count;
            const auto commands=frontendCourseWinnings(labels,purse,circuit,places,selected==0,phase);
            require(commands.size()==count,"Original winnings command count differs");
            for(const auto &command:commands) {
                int x,y,r,g,b,a;std::string text;fixture>>kind>>x>>y>>r>>g>>b>>a>>std::quoted(text);
                require(bool(fixture)&&kind=='T',"Truncated winnings text fixture");
                require(command.x==x&&command.y==y&&command.text==text&&command.colour==std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)},"Original winnings text/position/colour differs");++total;
            }
            if(circuit==0&&places==4&&((purse==0&&selected==0&&phase==.125f)||(purse==2&&selected==1&&phase==0))) {
                const auto layers=renderFrontendTextLayers(fonts,commands);require(layers.size()==commands.size(),"Winnings text layers missing");
                for(unsigned i=0;i<layers.size();++i) {
                    require(layers[i].shadow&&layers[i].right==(i>=2+places)&&layers[i].font==(i>=2+places?0u:4u),"Original course text styles lost");
                }
                const auto image=renderFrontendCourseWinnings(fonts,commands);unsigned pixels=0;
                require(image.width==1280&&image.height==960,"Wrong original course canvas");
                for(int y=0;y<image.height;++y)for(int x=0;x<image.width;++x)if(image.rgba[(y*image.width+x)*4+3]) {
                    ++pixels;require(y>=480&&x<1100,"Winnings block escaped its authored region");
                }
                require(pixels>500,"Course winnings rendered empty");
                std::ofstream out(std::string(argv[3])+"/winnings-"+std::to_string(images++)+".ppm",std::ios::binary);out<<"P6\n1280 960\n255\n";
                for(int y=0;y<960;++y)for(int x=0;x<1280;++x) {
                    const auto *pixel=&image.rgba[(y*1280+x)*4];char colour[3];
                    for(unsigned c=0;c<3;++c)colour[c]=char((pixel[c]*pixel[3]+24*(255-pixel[3]))/255);out.write(colour,3);
                }
            }
            ++cases;
        }
        require(cases==192&&total==1728&&images==2,"Incomplete original winnings coverage");
        std::cout<<"PASS192owned winnings cases,1728exact original text/position/colour requests;3purses,4circuits,3/4places,4pulse phases,selected/unselected;2original-font/shadow/right-aligned transparent rasters\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
