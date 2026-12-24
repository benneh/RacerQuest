// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_course_options.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==6,"frontend_course_info_art_tests executable assets textFixture glyphFixture output");
        const auto art=loadFrontendCourseInfoArtwork(argv[2],argv[1]);const auto fonts=readFrontendFonts(argv[1]);
        unsigned widePreviews=0;for(const auto &preview:art.planetPreviews) {
            require(preview.width>0&&preview.height>0&&!preview.rgba.empty(),"Original planet preview sprite is missing");
            widePreviews+=preview.width>preview.height;
        }
        require(widePreviews==art.planetPreviews.size(),"Original planet preview sprite is not widescreen");
        require(frontendCoursePreviewVisible(false)&&!frontendCoursePreviewVisible(true),
                "Original surface preview is not exclusive to CourseSelectionMenu");
        {const auto &preview=art.planetPreviews[0];std::ofstream out(std::string(argv[5])+"/planet-preview.ppm",std::ios::binary);
         out<<"P6\n"<<preview.width<<' '<<preview.height<<"\n255\n";for(size_t p=0;p<preview.rgba.size();p+=4)out.write((char*)&preview.rgba[p],3);}
        std::cout<<"Planet previews="<<art.planetPreviews[0].width<<'x'<<art.planetPreviews[0].height<<'\n';
        const auto options=readFrontendCourseWinningsLabels(argv[1]);std::ifstream fixture(argv[3]);char marker;
        unsigned cases=0,texts=0,portraits=0,images=0;
        while(fixture>>marker) {
            require(marker=='C',"Missing course info case");FrontendCourseInfoSnapshot info;bool mirror;unsigned count,portraitCount;
            fixture>>info.track>>mirror>>info.tournament>>info.prize>>info.required;
            for(auto &record:info.records)fixture>>record.seconds>>record.pilot>>std::quoted(record.holder);
            fixture>>count>>portraitCount;const auto commands=frontendCourseInfoCommands(art.labels,info);
            require(commands.size()==count,"Course info command count differs");
            for(const auto &command:commands) {
                int x,y,r,g,b,a;std::string text;fixture>>marker>>x>>y>>r>>g>>b>>a>>std::quoted(text);
                require(bool(fixture)&&marker=='T',"Truncated course info text");
                if(command.x!=x||command.y!=y||command.text!=text||command.colour!=std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)}) {
                    std::cerr<<"Case"<<cases<<" actual "<<command.x<<','<<command.y<<' '<<command.text<<" expected "<<x<<','<<y<<' '<<text<<'\n';
                    throw std::runtime_error("Original course info text/format/position/colour differs");
                }++texts;
            }
            const auto draws=frontendCourseInfoPortraits(art.labels,info);require(draws.size()==portraitCount,"Course portrait count differs");
            for(const auto &draw:draws) {
                unsigned slot;int x,y,r,g,b,a;float sx,sy;fixture>>marker>>slot>>x>>y>>sx>>sy>>r>>g>>b>>a;
                require(bool(fixture)&&marker=='P'&&draw.slot==slot&&draw.x==x&&draw.y==y&&draw.sx==sx&&draw.sy==sy&&draw.colour==std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)},"Original course portrait placement differs");++portraits;
            }
            if(info.track==0&&!mirror&&info.tournament&&info.prize&&(count==8||count==12)) {
                FrontendCourseOptionState state;
                const auto panel=renderFrontendCourseOptions(fonts,options,{FrontendCourseOption::Winnings},state,0,info.required,0,"",false,&art,&info);
                for(unsigned action=1;action<3;++action)for(const auto &draw:draws) {
                    const auto &r=panel.hitRects[action];const auto &portrait=art.portraits.at(draw.sprite);
                    require(r[2]<=draw.x*4||r[0]>=(draw.x+portrait.width*draw.sx)*4||r[3]<=draw.y*4||r[1]>=(draw.y+portrait.height*draw.sy)*4,"VR navigation overlaps authored portrait");
                }
                std::ofstream out(std::string(argv[5])+"/course-info-"+std::to_string(images++)+".ppm",std::ios::binary);out<<"P6\n1280 960\n255\n";
                for(unsigned pixel=0;pixel<1280*960;++pixel) {
                    char colour[3];const auto *base=&panel.base.rgba[pixel*4],*high=&panel.highlight.rgba[pixel*4];
                    for(unsigned c=0;c<3;++c) {const unsigned background=(base[c]*base[3]+24*(255-base[3]))/255;colour[c]=char((high[c]*high[3]+background*(255-high[3]))/255);}out.write(colour,3);
                }
            }
            ++cases;
        }
        require(cases==600&&texts==5600&&portraits==1200&&images==2,"Incomplete course information coverage");
        std::ifstream glyphs(argv[4]);unsigned entries=0,quads=0;
        constexpr unsigned addresses[]{0x4bf918,0x4bf8b0,0x4bf848,0x4bf8b0,0x4bf980,0x4bf918,0x4bf7e0};
        while(glyphs>>marker) {
            unsigned count;std::string text;glyphs>>count>>std::quoted(text);require(marker=='G'&&bool(glyphs),"Missing course glyph entry");
            FrontendFinishCommand command;command.x=100;command.y=50;command.text=text;
            const auto layers=renderFrontendTextLayers(fonts,{command});require(layers.size()==1,"Course glyph layer missing");
            const auto &layer=layers[0];const auto &font=fonts[layer.font];int width=0;for(unsigned char ch:layer.text)if(const auto *g=font.glyph(ch))width+=g->advance;
            int pen=100-(layer.right?width:layer.centered?width/2:0);unsigned actualCount=0;
            for(unsigned char ch:layer.text)if(const auto *glyph=font.glyph(ch)) {
                if(glyph->page>=0&&glyph->u>=0)for(int shadow=layer.shadow?1:0;shadow>=0;--shadow) {
                    unsigned address;std::array<int,9> expected;glyphs>>marker>>address;for(auto &v:expected)glyphs>>v;
                    const std::array<int,9> actual{pen+shadow,50+shadow,glyph->offsetX,glyph->offsetY,glyph->width,glyph->height,glyph->u,glyph->v,0};
                    if(!glyphs||marker!='Q'||address!=addresses[layer.font]||actual!=expected) {
                        std::cerr<<"Glyph entry "<<entries<<' '<<text<<" pen="<<pen<<" expected="<<expected[0]<<'\n';
                        throw std::runtime_error("Original course glyph alignment/font/shadow differs");
                    }++actualCount;++quads;
                }
                pen+=glyph->advance;
            }
            require(actualCount==count,"Course entry glyph count differs");++entries;
        }
        require(entries==62&&quads==1492,"Incomplete original header glyph coverage");
        FrontendCourseInfoSnapshot bounded;bounded.records[0]={60,0,std::string(32,'A')};
        const auto safe=frontendCourseInfoCommands(art.labels,bounded);
        require(safe.at(3).text.find(std::string(32,'A'))!=std::string::npos,"Native32character record name was truncated");
        std::cout<<"PASS600original course headers,5600exact text/precise-time requests,1200portrait placements;25courses/both layouts/free/prize/spent/4record states;62whole-entry strings/1492font,center,right,shadow quads;2composed original-font/portrait rasters;native bounded32character holder\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
