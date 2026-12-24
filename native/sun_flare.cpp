// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sun_flare.hpp"
#include "original_audio_tables.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
namespace {
long double x87Round(long double value) {
    if(value==0)return value;
    int exponent=0;const auto fraction=std::frexp(value,&exponent);
    return std::ldexp(std::nearbyint(std::ldexp(fraction,64)),exponent-64);
}
}
SunFlareRules readSunFlareRules(const std::string &executable) {
    AudioTables t(executable);SunFlareRules r;
    // These are numeric immediates in the owned overlay setup, not executable
    // code to run. Keep source-specific positions/scales out of the APK.
    if(t.u32(0x464210)!=0x1c2444c7)throw std::runtime_error("Unsupported sun overlay setup");
    const unsigned starts[]{0x464210,0x464249,0x46427d,0x4642b6,0x4642f2,0,0x464348,0};
    for(unsigned p=0;p<8;++p)if(starts[p]) {
        const unsigned at=starts[p];r.positions[p]={t.f32(at+4),t.f32(at+12),t.f32(at+20)};r.scales[p]=t.f32(at+28);
    }
    r.secondPosition={t.f32(0x4641e3),t.f32(0x4641eb),t.f32(0x4641f3)};
    r.secondScale=t.f32(0x4641d6);r.dimScale=t.f32(0x46432c);
    r.half=t.f32(0x4ac568);r.one=t.f32(0x4ac57c);r.sizeSlope=t.f32(0x4ac588);r.sizeBase=t.f32(0x4ac58c);
    r.flareAlpha=t.f32(0x4ac590);r.referenceHeight=t.f32(0x4ac594);r.referenceWidth=t.f32(0x4ac598);
    r.occlusionStep=t.f32(0x4ac59c);r.centreScale=t.f32(0x4ac5a0);r.fullAlpha=t.f32(0x4ac5a4);r.inverseAlpha=t.f32(0x4ac5a8);
    r.sunPause=t.f32(0x4ac5ac);r.flareLimit=t.f32(0x4ac5b0);r.flarePause=t.f32(0x4ac5b4);
    r.flareSizes={t.f32(0x4ad410),t.f32(0x4ad3f0),t.f32(0x4ad48c),t.f32(0x4ad228)};
    const uint64_t flash=uint64_t(t.u32(0x4ac5c0))|(uint64_t(t.u32(0x4ac5c4))<<32);std::memcpy(&r.flashScale,&flash,8);
    if(!std::isfinite(r.flashScale)||r.flashScale<0||r.flashScale>1)throw std::runtime_error("Invalid sun glare scale");
    return r;
}
std::vector<CourseSun> originalCourseSuns(const SunFlareRules &r,unsigned planet,unsigned course,unsigned players) {
    if(planet>=8||course>=4)throw std::invalid_argument("Invalid original sun course");
    if(players>1||planet==5||planet==7)return {};
    static constexpr std::array<uint8_t,4> colours[]{
        {255,253,225,255},{205,240,255,255},{255,244,190,255},{255,218,204,255},
        {255,230,180,255},{},{240,240,255,255},{}};
    CourseSun sun;sun.sprite=63;sun.position=r.positions[planet];sun.scale=r.scales[planet];sun.colour=colours[planet];
    if(planet==4&&course!=3){sun.scale=r.dimScale;sun.colour={128,115,90,100};}
    // The later weather setup dims Andobi's heavy-snow course after sun setup.
    if(planet==1&&course==2)sun.colour[3]=128;
    auto assign=[&](CourseSun &s,int base){
        // Original setup overwrites slot4's first sprite. Slot7 remains absent.
        const int offsets[]{0,1,2,3,5,6,7};const float factors[]{1,.75f,.63f,.43f,-.18f,-.43f,-1.35f};
        const float sizes[]{r.flareSizes[0],1,r.flareSizes[1],2,r.flareSizes[1],1,r.flareSizes[3]};
        const std::array<uint8_t,3> rgb[]{{255,255,200},{255,255,200},{180,255,180},{255,255,200},{255,200,200},{180,255,180},{255,180,180}};
        for(unsigned i=0;i<7;++i)s.flares[i]={base+offsets[i],factors[i],float(double(s.scale)*sizes[i]),rgb[i]};
    };
    assign(sun,65);std::vector<CourseSun> result{sun};
    if(planet==0){sun.slot=1;sun.sprite=64;sun.position=r.secondPosition;sun.scale=r.secondScale;sun.colour={255,220,190,255};assign(sun,73);result.push_back(sun);}
    return result;
}
SunFlareFrame originalSunFlareFrame(const SunFlareRules &r,const CourseSun &sun,int width,int height,
    int x,int y,unsigned occlusion,bool paused,float scroll,bool enabled) {
    if(width<1||height<1||width>16384||height>16384||x<-32768||x>32767||y<-32768||y>32767||occlusion>64||!std::isfinite(scroll)||scroll<0||scroll>1||sun.sprite<0||!std::isfinite(sun.scale)||sun.scale<=0)
        throw std::invalid_argument("Invalid sun screen inputs");
    SunFlareFrame frame;frame.sprites.push_back({sun.sprite});
    for(const auto &f:sun.flares)if(f.sprite>=0)frame.sprites.push_back({f.sprite});
    if(occlusion>49)return frame;
    const int cx=width/2,cy=height/2,dx=x-cx,dy=y-cy;
    const double wideCovered=double(r.one)-double(occlusion)*r.occlusionStep;
    const float covered=float(wideCovered);
    const float scale=float(wideCovered*sun.scale); // FST keeps the unspilled x87 value for FMUL.
    const auto squared=int64_t(dx)*dx+int64_t(dy)*dy;
    if(squared>INT32_MAX)throw std::invalid_argument("Sun projection outside original arithmetic range");
    const long double wideDistance=std::sqrt(static_cast<long double>(float(squared)))*r.centreScale;
    const float distance=float(wideDistance);
    const int centreAlpha=wideDistance<=r.one?int(double(r.fullAlpha)-double(distance)*r.fullAlpha):0;
    const int sizeAlpha=int(double(scale)/sun.scale)*centreAlpha;
    // Retail uses a signed alpha byte for the sun/flash paths, but an unsigned
    // byte for flare gain. Preserve the final low-byte colour semantics.
    const int signedAlpha=int8_t(sun.colour[3]);
    frame.flashAlpha=std::max(0,int(double(sizeAlpha)*signedAlpha*r.inverseAlpha));
    auto reference=[&](int value,int extent,float units){
        // AArch64 long double has more precision than x87. Round both FIDIV
        // and FMUL to its64significand bits before the truncating conversion.
        return int(x87Round(x87Round(static_cast<long double>(int16_t(value))/extent)*units));
    };
    auto &disc=frame.sprites[0];disc.visible=true;disc.x=reference(x,width,r.referenceWidth);disc.y=reference(y,height,r.referenceHeight);disc.sx=disc.sy=scale;disc.colour=sun.colour;
    const int pauseAlpha=paused?int(double(r.fullAlpha)-double(scroll)*r.sunPause):255;
    disc.colour[3]=uint8_t(pauseAlpha*signedAlpha/255);
    if(distance>r.flareLimit||!enabled)return frame;
    const float fade=float((double(r.flareLimit)-distance)*r.half*covered*(double(r.one)-double(scroll)*r.flarePause));
    const float gain=float(static_cast<long double>(sun.colour[3])*r.inverseAlpha*fade);
    const float size=float(double(r.sizeBase)-(double(r.one)-gain)*r.sizeSlope);
    unsigned at=1;
    for(const auto &f:sun.flares)if(f.sprite>=0) {
        auto &d=frame.sprites[at++];d.visible=true;
        d.x=reference(int(double(dx)*f.factor+cx),width,r.referenceWidth);
        d.y=reference(int(double(dy)*f.factor+cy),height,r.referenceHeight);
        d.sx=d.sy=float(double(size)*f.scale);d.colour={f.colour[0],f.colour[1],f.colour[2],uint8_t(int(double(gain)*r.flareAlpha))};
    }
    return frame;
}
unsigned originalSunOcclusion(int width,int height,int x,int y,const std::array<uint8_t,64> &blocked) {
    if(width<1||height<1||width>16384||height>16384)throw std::invalid_argument("Invalid sun depth extent");
    if(x<-500)return 50;
    unsigned count=0;
    for(int row=0;row<8;++row)for(int col=0;col<8;++col)
        count+=col<12-int64_t(x)||int64_t(width)-8-x<=col||row<12-int64_t(y)||int64_t(height)-8-y<=row||blocked[row*8+col]!=0;
    return count;
}
Texture decodeSunFlareSprite(const Bytes &asset) {
    asset.check(0,20);Texture out;out.width=asset.u16(0);out.height=asset.u16(2);
    const unsigned pages=asset.u16(12),table=asset.u32(16);
    if(out.width<1||out.height<1||out.width>2048||out.height>2048||!pages||pages>4096||asset.u8(4)!=0||asset.u8(5)!=3||table<20)
        throw std::runtime_error("Unsupported sun/flare RGBA sprite");
    asset.check(table,pages*8);out.rgba.assign(size_t(out.width)*out.height*4,0);out.clampS=out.clampT=true;
    unsigned x=0,y=0,rowHeight=0;
    for(unsigned page=0;page<pages;++page) {
        const unsigned at=table+page*8,w=asset.u16(at),h=asset.u16(at+2),offset=asset.u32(at+4);
        if(!w||!h||w>unsigned(out.width)||h>unsigned(out.height)||offset<table+pages*8)throw std::runtime_error("Invalid sun sprite page");
        if(x+w>unsigned(out.width)){x=0;y+=rowHeight;rowHeight=0;}
        if(y+h>unsigned(out.height))throw std::runtime_error("Sun sprite page outside image");
        const unsigned stride=w*4;asset.check(offset,size_t(stride)*h);
        for(unsigned py=0;py<h;++py)for(unsigned px=0;px<w;++px)for(unsigned c=0;c<4;++c)
            out.rgba[((y+h-1-py)*out.width+x+px)*4+c]=asset.u8(offset+py*stride+px*4+c);
        x+=w;rowHeight=std::max(rowHeight,h);
    }
    return out;
}
SunFlareArtwork loadSunFlareArtwork(const std::string &path) {
    const auto block=Bytes::read(path);SunFlareArtwork result;const unsigned ids[]{28,109,86};
    for(unsigned i=0;i<3;++i)result.textures[i]=decodeSunFlareSprite(block.asset(ids[i],1,0));return result;
}
}
