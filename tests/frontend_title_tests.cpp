// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_title.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static void decoderCases() {
    for(unsigned descriptor:{0u,8u,16u,32u,48u,56u})for(bool rle:{false,true}) {
        std::vector<uint8_t> data(18);data[2]=rle?11:3;data[12]=data[14]=2;data[16]=8;data[17]=uint8_t(descriptor);
        if(rle)data.push_back(3);
        for(unsigned row=0;row<2;++row)for(unsigned col=0;col<2;++col) {
            const unsigned x=descriptor&16?1-col:col,y=descriptor&32?row:1-row;data.push_back(uint8_t((y*2+x)*70));
        }
        const auto decoded=decodeFrontendTga(Bytes(data));for(unsigned i=0;i<4;++i) {
            for(unsigned c=0;c<3;++c)require(decoded.rgba[i*4+c]==i*70,"Grayscale TGA origin differs");require(decoded.rgba[i*4+3]==255,"Grayscale TGA incorrectly used pixel as alpha");
        }
        data.pop_back();bool rejected=false;try{decodeFrontendTga(Bytes(data));}catch(const std::exception &){rejected=true;}require(rejected,"Truncated grayscale TGA accepted");
    }
    // Four independently specified colours, stored in each possible TGA origin.
    const std::array<std::array<uint8_t,4>,4> colours{{{255,0,0,255},{0,255,0,128},{0,0,255,64},{255,255,255,0}}};
    for(unsigned descriptor:{8u,24u,40u,56u})for(bool rle:{false,true}) {
        std::vector<uint8_t> data(18);data[2]=rle?10:2;data[12]=data[14]=2;data[16]=32;data[17]=uint8_t(descriptor);
        if(rle)data.push_back(3); // One raw RLE packet, not a run packet.
        for(unsigned row=0;row<2;++row)for(unsigned col=0;col<2;++col) {
            const unsigned x=descriptor&16?1-col:col,y=descriptor&32?row:1-row;const auto &c=colours[y*2+x];
            for(auto value:{c[2],c[1],c[0],c[3]})data.push_back(value);
        }
        const auto decoded=decodeFrontendTga(Bytes(data));
        for(unsigned i=0;i<4;++i)for(unsigned c=0;c<4;++c)require(decoded.rgba[i*4+c]==colours[i][c],"TGA origin/channel/alpha differs");
        data.pop_back();bool rejected=false;try{decodeFrontendTga(Bytes(data));}catch(const std::exception &){rejected=true;}require(rejected,"Truncated TGA accepted");
    }
    std::vector<uint8_t> run(18);run[2]=10;run[12]=run[14]=2;run[16]=24;run.insert(run.end(),{131,3,2,1});
    const auto image=decodeFrontendTga(Bytes(run));for(unsigned i=0;i<4;++i)require(image.rgba[i*4]==1&&image.rgba[i*4+1]==2&&image.rgba[i*4+2]==3&&image.rgba[i*4+3]==255,"TGA repeated run differs");
    run[18]=132;bool rejected=false;try{decodeFrontendTga(Bytes(run));}catch(const std::exception &){rejected=true;}require(rejected,"Oversized TGA packet accepted");
    run[18]=131;run[1]=1;rejected=false;try{decodeFrontendTga(Bytes(run));}catch(const std::exception &){rejected=true;}require(rejected,"Unsupported palette TGA accepted");
    run[1]=0;run[12]=run[13]=0;rejected=false;try{decodeFrontendTga(Bytes(run));}catch(const std::exception &){rejected=true;}require(rejected,"Zero-size TGA accepted");
}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_title_tests imagesDirectory timelineFixture pixelFixture");decoderCases();
        const auto art=loadFrontendTitleArtwork(argv[1]);std::ifstream images(argv[3]);std::string name;unsigned w,h,visible,imageCases=0;uint64_t hash,pixels=0;
        const char *names[]{"settings_btn_strch_sel.tga","podhangar_backdrop.tga","podhangar_backdrop2.tga","greyedsplash.tga","episode1.tga","star.tga","wars.tga","racer.tga"};
        while(images>>name>>w>>h>>hash>>visible) {
            const auto at=std::find(std::begin(names),std::end(names),name);require(at!=std::end(names),"Unknown title reference image");
            const auto &image=art.sprites.at(size_t(at-std::begin(names)));uint64_t actual=14695981039346656037ull;unsigned alpha=0;
            for(auto b:image.rgba)actual=(actual^b)*1099511628211ull;for(size_t i=3;i<image.rgba.size();i+=4)alpha+=image.rgba[i]!=0;
            require(image.width==int(w)&&image.height==int(h)&&actual==hash&&alpha==visible&&image.clampS&&image.clampT,"Owned title TGA dimensions/RGBA pixels differ");pixels+=uint64_t(w)*h;++imageCases;
        }
        require(imageCases==8,"Incomplete title image reference");
        std::ifstream fixture(argv[2]);char marker;unsigned cases=0,sprites=0,callbacks=0;float worst=0;
        while(fixture>>marker) {
            require(marker=='C',"Missing splash case");unsigned hz,page,alternate,count,updates;float dt,slide,episode,racer;
            FrontendTitleTimeline timeline;fixture>>hz>>page>>alternate>>dt>>timeline.slide>>timeline.episode>>timeline.racer>>slide>>episode>>racer>>count>>updates;
            timeline.advance(dt);worst=std::max({worst,std::abs(timeline.slide-slide),std::abs(timeline.episode-episode),std::abs(timeline.racer-racer)});
            const auto frame=timeline.frame(page,alternate);require(frame.sprites.size()==count,"Original splash sprite count differs");
            for(const auto &draw:frame.sprites) {
                unsigned slot,r,g,b,a,flags;int x,y;float sx,sy;fixture>>marker>>slot>>x>>y>>sx>>sy>>r>>g>>b>>a>>flags;
                if(!fixture||marker!='D'||draw.slot!=slot||draw.x!=x||draw.y!=y||draw.sx!=sx||draw.sy!=sy||draw.flags!=flags||draw.colour!=std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)}) {
                    std::cerr<<"Frame"<<cases<<" hz="<<hz<<" slot="<<draw.slot<<" actual="<<draw.x<<','<<draw.y<<" expected="<<x<<','<<y<<'\n';throw std::runtime_error("Original splash sprite state differs");
                }++sprites;
            }
            std::array<bool,2> overlays{};for(unsigned i=0;i<updates;++i) {
                unsigned id,value;fixture>>marker>>id>>value;require(bool(fixture)&&marker=='U'&&(id==0||id==256),"Truncated splash overlay update");overlays[id==256]=value!=0;++callbacks;
            }
            require(frame.overlays==overlays,"Original splash overlay visibility differs");++cases;
        }
        require(cases==10170&&sprites==30510&&worst<.000001f,"Incomplete/mismatched original splash timeline");
        std::cout<<"PASS"<<cases<<"owned splash frames,"<<sprites<<"sprite states,"<<callbacks<<"overlay updates at72/90/120Hz;8owned TGA images/"<<pixels<<"RGBA pixels,origins,alpha,RLE/raw,malformed input rejection;timer error="<<worst<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
