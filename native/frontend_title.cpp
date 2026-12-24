// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_title.hpp"
namespace rq {
Texture decodeFrontendTga(const Bytes &bytes) {
    bytes.check(0,18);auto little=[&](unsigned at){return unsigned(bytes.u8(at))|(unsigned(bytes.u8(at+1))<<8);};
    const auto kind=bytes.u8(2),bits=bytes.u8(16),descriptor=bytes.u8(17);
    const bool grayscale=kind==3||kind==11,rle=kind==10||kind==11;
    const unsigned width=little(12),height=little(14),stride=bits/8;
    if(bytes.u8(1)!=0||(!grayscale&&kind!=2&&kind!=10)||(grayscale?bits!=8:(bits!=24&&bits!=32))||!width||!height||width>4096||height>4096||
       (descriptor&0xc0)||((descriptor&15)!=0&&(descriptor&15)!=8)||(bits==24&&(descriptor&15)))throw std::runtime_error("Unsupported frontend TGA image");
    size_t at=18+bytes.u8(0);const size_t count=size_t(width)*height;
    if(!rle)bytes.check(at,count*stride);else bytes.check(at,((count+127)/128)*(stride+1));
    Texture image;image.width=int(width);image.height=int(height);image.clampS=image.clampT=true;image.rgba.assign(count*4,0);
    auto pixel=[&] {
        bytes.check(at,stride);const std::array<uint8_t,4> p=grayscale?std::array<uint8_t,4>{bytes.u8(at),bytes.u8(at),bytes.u8(at),255}:
            std::array<uint8_t,4>{bytes.u8(at+2),bytes.u8(at+1),bytes.u8(at),stride==4?bytes.u8(at+3):uint8_t(255)};
        at+=stride;return p;
    };
    auto store=[&](size_t index,const std::array<uint8_t,4> &p) {
        const unsigned col=unsigned(index%width),row=unsigned(index/width);
        const unsigned x=descriptor&0x10?width-1-col:col,y=descriptor&0x20?row:height-1-row;
        std::copy(p.begin(),p.end(),image.rgba.begin()+(size_t(y)*width+x)*4);
    };
    for(size_t index=0;index<count;) {
        const auto packet=rle?bytes.u8(at++):uint8_t(0);const unsigned length=rle?(packet&127)+1:1;
        if(length>count-index)throw std::runtime_error("Title TGA packet exceeds image");
        if(packet&128){const auto p=pixel();for(unsigned n=0;n<length;++n)store(index++,p);}
        else for(unsigned n=0;n<length;++n)store(index++,pixel());
    }
    return image;
}
namespace {
void validate(const FrontendTitleTimeline &timeline) {
    if(!std::isfinite(timeline.slide)||!std::isfinite(timeline.episode)||!std::isfinite(timeline.racer)||
       timeline.slide<0||timeline.slide>2||timeline.episode<0||timeline.episode>1||timeline.racer<0||timeline.racer>1)
        throw std::runtime_error("Invalid title timeline");
}
}
void FrontendTitleTimeline::advance(float dt) {
    validate(*this);if(!std::isfinite(dt)||dt<0||dt>10)throw std::runtime_error("Invalid title timestep");
    slide=std::max(0.f,float(double(slide)-dt));
    if(slide<=0)episode=std::max(0.f,float(double(episode)-dt));
    if(episode<=.5f)racer=std::max(0.f,float(double(racer)-double(dt)*5));
}
FrontendTitleFrame FrontendTitleTimeline::frame(unsigned page,bool alternate) const {
    validate(*this);if(page>65535)throw std::runtime_error("Invalid title page");
    FrontendTitleFrame result;const unsigned background=page==11?(alternate?77:80):page==129?78:78+(page&1);
    auto sprite=[&](unsigned slot,int x,int y,uint8_t alpha=254) {
        FrontendTitleSprite draw;draw.slot=slot;draw.x=x;draw.y=y;draw.colour[3]=alpha;result.sprites.push_back(draw);
    };
    sprite(background,0,0);
    if(!alternate) {
        const int y=int(18.-double(slide)*100.);sprite(82,12,y);sprite(83,155,y);
        sprite(81,14,51,uint8_t(int((1.-double(episode))*254.)));sprite(84,int(12.-double(racer)*320.),70);
        result.overlays={slide<=0,racer<=0};
    }
    return result;
}
FrontendTitleArtwork loadFrontendTitleArtwork(const std::string &directory) {
    FrontendTitleArtwork art;
    const char *names[]{"settings_btn_strch_sel.tga","podhangar_backdrop.tga","podhangar_backdrop2.tga","greyedsplash.tga","episode1.tga","star.tga","wars.tga","racer.tga"};
    for(unsigned i=0;i<8;++i)art.sprites[i]=decodeFrontendTga(Bytes::read(directory+"/"+names[i]));return art;
}
}
