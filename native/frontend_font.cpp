// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_font.hpp"
#include "frontend.hpp"
#include "physics.hpp"
#include "career.hpp"
#include "frontend_course_options.hpp"
#include "frontend_profile.hpp"
#include "frontend_start.hpp"
#include <sstream>
#include <iomanip>
namespace rq {
std::array<float,7> frontendStatBars(const PodStats &s) {
    // Retail ComputeStatBars (0x449330); the square roots return single precision.
    std::array<float,7> result{s.antiSkid,s.turnResponse*.001f,
        float(1.-double(std::sqrt(s.acceleration))*.4761905074119568),
        (s.maxSpeed-450.f)*.005f,float(8./double(std::sqrt(s.airBrakeInv*.5f))-double(1.68f)),
        s.coolRate*.05f,s.repairRate};
    for(auto &v:result) {if(!std::isfinite(v))throw std::runtime_error("Invalid vehicle stat meter");v=std::clamp(v,.05f,1.f);}
    return result;
}
Texture decodeFrontendIntensitySprite(const Bytes &asset,bool saturated) {
    asset.check(0,20);
    Texture out;out.width=asset.u16(0);out.height=asset.u16(2);
    const unsigned pages=asset.u16(12);
    if(out.width<1||out.height<1||out.width>2048||out.height>2048||!pages||pages>4096||asset.u8(4)!=4||asset.u8(5)!=0)
        throw std::runtime_error("Unsupported front-end intensity sprite");
    asset.check(20,pages*8);out.rgba.assign(size_t(out.width)*out.height*4,0);out.clampS=out.clampT=true;
    unsigned x=0,y=0,rowHeight=0;
    for(unsigned i=0;i<pages;++i) {
        const size_t at=20+i*8;const unsigned w=asset.u16(at),h=asset.u16(at+2),offset=asset.u32(at+4);
        if(!w||!h||w>unsigned(out.width)||h>unsigned(out.height)||offset<20+pages*8)
            throw std::runtime_error("Invalid front-end sprite page");
        if(x+w>unsigned(out.width)){x=0;y+=rowHeight;rowHeight=0;}
        if(y+h>unsigned(out.height))throw std::runtime_error("Front-end sprite page outside image");
        const unsigned stride=((w+15)&~15u)/2;asset.check(offset,size_t(stride)*h);
        for(unsigned py=0;py<h;++py)for(unsigned px=0;px<w;++px) {
            const auto packed=asset.u8(offset+py*stride+px/2);
            const uint8_t intensity=((px&1)?packed&15:packed>>4)*17;
            // Draw1/Draw/Quad3 map V=0 to each page's bottom edge. Flip
            // individual pages, not the assembled image (tall sprites differ).
            auto *dest=&out.rgba[((y+h-1-py)*out.width+x+px)*4];
            std::fill(dest,dest+3,saturated?255:intensity);dest[3]=intensity;
        }
        x+=w;rowHeight=std::max(rowHeight,h);
    }
    return out;
}
FrontendStatSprites readFrontendStatSprites(const std::string &blockPath) {
    const auto block=Bytes::read(blockPath);FrontendStatSprites result;
    const unsigned ids[]{26,145,147,148,138,146};
    for(unsigned i=0;i<result.size();++i)result[i]=decodeFrontendIntensitySprite(block.asset(ids[i],1,0),i!=0);
    return result;
}
Texture decodeFrontendPortrait(const Bytes &asset) {
    asset.check(0,20);Texture out;out.width=asset.u16(0);out.height=asset.u16(2);
    const unsigned pages=asset.u16(12),palette=asset.u32(8),table=asset.u32(16);
    if(out.width<1||out.height<1||out.width>2048||out.height>2048||!pages||pages>4096||
       asset.u8(4)!=2||asset.u8(5)!=1||table<20||palette<table+pages*8)
        throw std::runtime_error("Unsupported front-end portrait");
    asset.check(table,pages*8);asset.check(palette,512);
    out.rgba.assign(size_t(out.width)*out.height*4,0);out.clampS=out.clampT=true;
    unsigned x=0,y=0,rowHeight=0;
    for(unsigned page=0;page<pages;++page) {
        const unsigned at=table+page*8,w=asset.u16(at),h=asset.u16(at+2),offset=asset.u32(at+4);
        if(!w||!h||w>unsigned(out.width)||h>unsigned(out.height)||offset<palette+512)
            throw std::runtime_error("Invalid portrait page");
        if(x+w>unsigned(out.width)){x=0;y+=rowHeight;rowHeight=0;}
        if(y+h>unsigned(out.height))throw std::runtime_error("Portrait page outside image");
        const unsigned stride=(w+7)&~7u;asset.check(offset,size_t(stride)*h);
        for(unsigned py=0;py<h;++py)for(unsigned px=0;px<w;++px) {
            // Retail 0x445ee0 converts the big-endian RGBA5551 palette to
            // ARGB1555. Expand that same colour to the native RGBA8 texture.
            const auto c=asset.u16(palette+asset.u8(offset+py*stride+px)*2);
            auto *d=&out.rgba[((y+h-1-py)*out.width+x+px)*4];
            d[0]=((c>>11)&31)*255/31;d[1]=((c>>6)&31)*255/31;d[2]=((c>>1)&31)*255/31;d[3]=(c&1)?255:0;
        }
        x+=w;rowHeight=std::max(rowHeight,h);
    }
    return out;
}
FrontendResultsArtwork loadFrontendResultsArtwork(const std::string &directory,const std::string &executable) {
    FrontendResultsArtwork out;out.labels=readFrontendResultsLabels(executable);
    const auto block=Bytes::read(directory+"/out_spriteblock.bin");
    for(unsigned i=0;i<23;++i)out.portraits[i]=decodeFrontendPortrait(block.asset(out.labels.portraitIds[i],1,0));
    const unsigned ids[]{89,91,88,90};
    for(unsigned i=0;i<4;++i)out.scrollbar[i]=decodeFrontendIntensitySprite(block.asset(ids[i],1,0),true);
    return out;
}
void FrontendResultsScrollbar::advance(bool moreAbove,bool moreBelow,float dt) {
    if(!std::isfinite(dt)||dt<0||dt>10||!std::isfinite(upAlpha)||!std::isfinite(downAlpha))
        throw std::runtime_error("Invalid results scrollbar clock");
    constexpr float rate=838.2000122070312f;
    upAlpha=std::clamp(float(double(upAlpha)+double(moreAbove?rate:-rate)*dt),0.f,254.f);
    downAlpha=std::clamp(float(double(downAlpha)+double(moreBelow?rate:-rate)*dt),0.f,254.f);
}
std::vector<FrontendStatDraw> FrontendResultsScrollbar::draws(bool moreAbove,bool moreBelow,uint32_t held,int x,int y,int length) const {
    if(!std::isfinite(upAlpha)||!std::isfinite(downAlpha)||upAlpha<0||upAlpha>254||downAlpha<0||downAlpha>254)
        throw std::runtime_error("Invalid results scrollbar alpha");
    const std::array<uint8_t,4> gold{163,190,17,254},cyan{50,255,255,254};
    auto up=cyan,down=cyan;up[3]=uint8_t(upAlpha);down[3]=uint8_t(downAlpha);
    std::vector<FrontendStatDraw> out{{177,0,x-20,y-7,1,1,up},{178,1,x-27,y-11,1,1,gold},
        {180,0,x-20,y+length+23,1,1,down},{181,1,x-27,y+length+15,1,1,gold},{183,3,x-17,y+18,1,length*.33329999446868896f,gold}};
    if(moreAbove&&(held&0x4000))out.push_back({179,2,x-32,y-17,1,1,cyan});
    if(moreBelow&&(held&0x8000))out.push_back({182,2,x-32,y+length-19,1,1,cyan});
    std::sort(out.begin(),out.end(),[](const auto &a,const auto &b){return a.slot<b.slot;});return out;
}
std::string frontendResultsTime(float seconds) {
    if(!std::isfinite(seconds)||seconds<0||seconds>60000)throw std::runtime_error("Invalid results time");
    const double minutesF=double(seconds)*double(.01666666753590107f);int minutes=int(minutesF);
    const double secondsF=(minutesF-minutes)*60.;int secs=int(secondsF);
    int millis=int((secondsF-secs+double(.0005000000237487257f))*1000.);
    if(millis==1000){millis=0;++secs;if(secs==60)++minutes;}
    std::ostringstream out;if(minutes)out<<minutes<<':';out<<std::setfill('0')<<std::setw(2)<<secs<<'.'<<std::setw(3)<<millis;return out.str();
}
std::string frontendFinishTime(float seconds) {
    if(!std::isfinite(seconds)||seconds<0||seconds>60000)throw std::runtime_error("Invalid finish time");
    const double minutesF=double(seconds)*double(.01666666753590107f);int minutes=int(minutesF);
    const double secondsF=(minutesF-minutes)*60.;int secs=int(secondsF);
    int hundredths=int((secondsF-secs+double(.004999999888241291f))*100.);
    if(hundredths==100){hundredths=0;++secs;if(secs==60)++minutes;}
    std::ostringstream out;if(minutes)out<<minutes<<':';out<<std::setfill('0')<<std::setw(2)<<secs<<'.'<<std::setw(2)<<hundredths;return out.str();
}
FrontendDealSprites readFrontendDealSprites(const std::string &blockPath) {
    const auto block=Bytes::read(blockPath);FrontendDealSprites result;
    for(unsigned i=0;i<result.size();++i)result[i]=decodeFrontendIntensitySprite(block.asset(i?148+i:26,1,0),i!=0);
    return result;
}
FrontendUpgradeSprites readFrontendUpgradeSprites(const std::string &blockPath) {
    const auto block=Bytes::read(blockPath);FrontendUpgradeSprites result;
    const unsigned ids[]{26,143,144,139,141,142,140};
    for(unsigned i=0;i<result.size();++i)result[i]=decodeFrontendIntensitySprite(block.asset(ids[i],1,0),i!=0);
    return result;
}
std::vector<FrontendStatDraw> frontendUpgradeGridDraws(unsigned selected,const std::array<uint8_t,7> &health,float phase) {
    if(selected>=8||!std::isfinite(phase)||phase<0||phase>.4f)throw std::runtime_error("Invalid upgrade grid artwork");
    const auto alpha=uint8_t(std::min(float(double(phase)*2.5*255),254.f));
    const std::array<uint8_t,4> cyan{50,255,255,alpha},gold{163,190,17,alpha};
    std::vector<FrontendStatDraw> result;
    auto add=[&](unsigned slot,unsigned sprite,int x,int y,float sx,float sy,std::array<uint8_t,4> colour){result.push_back({slot,sprite,x,y,sx,sy,colour});};
    for(unsigned i=0;i<8;++i) {
        const int x=210+40*(i%2),y=20+35*(i/2);
        add(98+i,i==7?3:1,x+7,y+(i==7?2:1),1,1,cyan);
        add(106+i,i==7?4:2,x+5,y,1,1,gold);
        if(i==selected)add(i==7?115:114,i==7?6:5,x,y-(i==7?4:7),1,1,cyan);
        if(i<7) {
            const float value=health[i]*.003921568393707275f,empty=1.f-value;
            add(144+i*2,0,x+41,y+2,.375f,3.75f*empty,{0,0,0,alpha});
            add(145+i*2,0,x+41,int(double(y+2)+30.*empty),.375f,3.75f*value,
                {uint8_t(int(double(empty)*255)),uint8_t(int(double(value)*255)),0,alpha});
        }
    }
    std::sort(result.begin(),result.end(),[](const auto &a,const auto &b){return a.slot<b.slot;});
    return result;
}
const FrontendGlyph *FrontendFont::glyph(unsigned char ch) const {
    if(ch=='_')ch=' ';
    if(ch>='a'&&ch<='z'&&last<'a')ch-=32;
    return ch>=first&&ch<=last?&glyphs.at(ch-first):nullptr;
}
int FrontendFont::width(const std::string &text) const {
    int result=0;
    for(size_t i=0;i<text.size();++i) {
        auto ch=static_cast<unsigned char>(text[i]);
        if(ch==0||ch=='\n')break;
        if(ch=='~') {
            if(++i>=text.size()||text[i]=='n')break;
            if(text[i]!='~')continue;
        }
        if(const auto *g=glyph(ch))result+=g->advance;
    }
    return result;
}
namespace {
struct Line {std::string text;bool selected,title;int option;};
void blitFrontendSprite(Texture &image,const Texture &source,float left,float top,float w,float h,const std::array<uint8_t,4> &colour,std::array<int,4> clip={0,0,1<<28,1<<28}) {
    if(w<=0||h<=0)return;
    for(int py=std::max({0,int(top),clip[1]});py<std::min({image.height,int(std::ceil(top+h)),clip[3]});++py)
        for(int px=std::max({0,int(left),clip[0]});px<std::min({image.width,int(std::ceil(left+w)),clip[2]});++px) {
            const int u=int((px+.5f-left)/w*source.width),v=int((py+.5f-top)/h*source.height);
            if(u<0||v<0||u>=source.width||v>=source.height)continue;
            const auto *s=&source.rgba[(v*source.width+u)*4];auto *d=&image.rgba[(py*image.width+px)*4];
            const unsigned alpha=s[3]*colour[3]/255,combined=alpha*255+d[3]*(255-alpha);
            if(combined)for(unsigned c=0;c<3;++c)d[c]=uint8_t(((s[c]*colour[c]/255)*alpha*255+d[c]*d[3]*(255-alpha))/combined);
            d[3]=uint8_t((combined+127)/255);
        }
}
void clipFrontendSpriteToFrame(Texture &image,const Texture &frame,float left,float top,float w,float h) {
    if(w<=0||h<=0||frame.width<=0||frame.height<=0)return;
    // The race-place banners are rectangular, while the authored tile frame
    // has cut-away corners.  Flood from the frame edges to identify its true
    // exterior, then remove banner pixels there before the frame is overlaid.
    std::vector<uint8_t> exterior(size_t(frame.width)*frame.height,0);
    std::vector<unsigned> pending;pending.reserve(exterior.size());
    auto visit=[&](int x,int y) {
        if(x<0||y<0||x>=frame.width||y>=frame.height)return;
        const unsigned at=unsigned(y*frame.width+x);
        if(exterior[at]||frame.rgba[at*4+3])return;
        exterior[at]=1;pending.push_back(at);
    };
    for(int x=0;x<frame.width;++x){visit(x,0);visit(x,frame.height-1);}
    for(int y=0;y<frame.height;++y){visit(0,y);visit(frame.width-1,y);}
    for(size_t next=0;next<pending.size();++next) {
        const int at=int(pending[next]),x=at%frame.width,y=at/frame.width;
        visit(x-1,y);visit(x+1,y);visit(x,y-1);visit(x,y+1);
    }
    for(int py=std::max(0,int(top));py<std::min(image.height,int(std::ceil(top+h)));++py)
        for(int px=std::max(0,int(left));px<std::min(image.width,int(std::ceil(left+w)));++px) {
            const int u=int((px+.5f-left)/w*frame.width),v=int((py+.5f-top)/h*frame.height);
            if(u<0||v<0||u>=frame.width||v>=frame.height||!exterior[v*frame.width+u])continue;
            auto *pixel=&image.rgba[(py*image.width+px)*4];
            pixel[0]=pixel[1]=pixel[2]=pixel[3]=0;
        }
}
void draw(Texture &image,const FrontendFont &font,const std::string &text,float x,float top,float scale,
          const std::array<uint8_t,3> &colour) {
    int offset=0;for(const auto &g:font.glyphs)offset=std::max(offset,g.offsetY);
    const float y=top+offset*scale;
    for(unsigned char ch:text) {
        const auto *g=font.glyph(ch);if(!g)continue;
        if(g->page>=0&&g->u>=0) {
            const auto &page=font.pages.at(g->page);
            const float left=x-g->offsetX*scale,upper=y-g->offsetY*scale;
            for(int py=std::max(0,int(std::floor(upper)));py<std::min(image.height,int(std::ceil(upper+g->height*scale)));++py)
                for(int px=std::max(0,int(std::floor(left)));px<std::min(image.width,int(std::ceil(left+g->width*scale)));++px) {
                    const int sx=int(std::floor((px+.5f-left)/scale)),sy=int(std::floor((py+.5f-upper)/scale));
                    if(sx<0||sx>=g->width||sy<0||sy>=g->height)continue;
                    const unsigned alpha=page.rgba[((g->v+sy)*64+g->u+sx)*4+3];
                    auto *p=&image.rgba[(py*image.width+px)*4];
                    const unsigned combined=alpha*255+p[3]*(255-alpha);
                    if(combined)for(unsigned c=0;c<3;++c)
                        p[c]=uint8_t((colour[c]*alpha*255+p[c]*p[3]*(255-alpha))/combined);
                    p[3]=uint8_t((combined+127)/255);
                }
        }
        x+=g->advance*scale;
    }
}
}
std::vector<FrontendFinishTextLayer> renderFrontendTextLayers(const FrontendFonts &fonts,const std::vector<FrontendFinishCommand> &commands) {
    std::vector<FrontendFinishTextLayer> layers;
    for(unsigned i=0;i<commands.size();++i) {
        const auto &command=commands[i];
        if(command.kind!=FrontendFinishCommand::Kind::Text&&command.kind!=FrontendFinishCommand::Kind::Time)continue;
        FrontendFinishTextLayer layer;layer.command=i;std::string value=command.text;
        if(command.kind==FrontendFinishCommand::Kind::Time)value+=frontendFinishTime(command.seconds);
        for(size_t at=0;at<value.size();) {
            if(value[at]!='~'){layer.text+=value[at++];continue;}
            if(++at==value.size())throw std::runtime_error("Truncated finish text control");
            const char op=value[at++];
            if(op=='f') {
                if(at==value.size()||value[at]<'0'||value[at]>'6')throw std::runtime_error("Invalid finish font");
                layer.font=unsigned(value[at++]-'0');
            }else if(op=='s')layer.shadow=!layer.shadow;
            else if(op=='r')layer.right=true;
            else if(op=='c')layer.centered=true;
            else if(op=='~')layer.text+='~';
            else throw std::runtime_error("Unsupported finish text control");
        }
        const auto &font=fonts.at(layer.font);int left=0,right=0,top=0,bottom=0,pen=0,ascent=0;
        for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        for(unsigned char ch:layer.text)if(const auto *g=font.glyph(ch)) {
            if(g->page>=0&&g->u>=0){left=std::min(left,pen-g->offsetX);right=std::max(right,pen-g->offsetX+g->width);top=std::min(top,-g->offsetY);bottom=std::max(bottom,-g->offsetY+g->height);}
            pen+=g->advance;
        }
        if(layer.shadow){++right;++bottom;}
        // Markup has already been consumed. Width(text) parses markup again,
        // which would mistake a decoded literal tilde for another control.
        layer.offsetX=left-(layer.right?pen:layer.centered?pen/2:0);layer.offsetY=top;
        auto &image=layer.texture;image.width=std::max(1,right-left)*4;image.height=std::max(1,bottom-top)*4;
        if(image.width>8192||image.height>1024)throw std::runtime_error("Oversized finish text layer");
        image.clampS=image.clampT=true;image.rgba.assign(size_t(image.width)*image.height*4,0);
        // Retail emits shadow then foreground for each glyph; wide digit
        // bitmaps overlap their advances, so whole-string shadow passes differ.
        pen=0;
        for(unsigned char ch:layer.text)if(const auto *g=font.glyph(ch)) {
            const std::string glyph(1,char(ch));
            if(layer.shadow)draw(image,font,glyph,float(pen+1-left)*4,float(1-top-ascent)*4,4,{0,0,0});
            draw(image,font,glyph,float(pen-left)*4,float(-top-ascent)*4,4,{255,255,255});pen+=g->advance;
        }
        layers.push_back(std::move(layer));
    }
    return layers;
}
static void blitFrontendButtonLabel(Texture &target,const FrontendFonts &fonts,const std::string &text,
        unsigned fontIndex,const std::array<int,4> &rect,std::array<uint8_t,4> colour) {
    // Use the original start-menu widget placement for every themed button.
    const auto &font=fonts.at(fontIndex);
    const int x=rect[0]+(rect[2]-rect[0]+1-font.width(text))/2;
    int y=rect[1]+(rect[3]-rect[1]+1-frontendWidgetTextHeight(font,text))/2;
    if(fontIndex==6)y+=6;
    FrontendFinishCommand command;command.text="~f"+std::to_string(fontIndex)+text;command.colour=colour;
    for(const auto &layer:renderFrontendTextLayers(fonts,{command}))
        blitFrontendSprite(target,layer.texture,(x+layer.offsetX)*2.f,(y+layer.offsetY)*2.f,
            layer.texture.width*.5f,layer.texture.height*.5f,colour);
}
FrontendFinishPanel renderFrontendFinish(const FrontendFonts &fonts,const std::string &spriteBlock,const std::vector<FrontendFinishCommand> &commands) {
    FrontendFinishPanel panel;const auto block=Bytes::read(spriteBlock);
    for(unsigned i=0;i<3;++i)panel.trophies[i]=decodeFrontendPortrait(block.asset(92+i,1,0));
    panel.layers=renderFrontendTextLayers(fonts,commands);
    return panel;
}
Texture renderFrontendCourseWinnings(const FrontendFonts &fonts,const std::vector<FrontendFinishCommand> &commands,const FrontendHorizontalAxisArtwork *axis) {
    Texture image;image.width=1280;image.height=960;image.clampS=image.clampT=true;image.rgba.assign(1280*960*4,0);
    // CourseInfo enters with navigation disabled. Its rings/separator remain
    // visible; text is rendered over sprites as in the original front end.
    if(axis)for(const auto &d:FrontendHorizontalAxis{}.draws(38)) {
        const auto &sprite=axis->sprites.at(d.sprite);
        blitFrontendSprite(image,sprite,float(d.x)*4,float(d.y)*4,sprite.width*d.sx*4,sprite.height*d.sy*4,d.colour);
    }
    for(const auto &layer:renderFrontendTextLayers(fonts,commands)) {
        const auto &command=commands.at(layer.command);
        blitFrontendSprite(image,layer.texture,float(command.x+layer.offsetX)*4,float(command.y+layer.offsetY)*4,
            float(layer.texture.width),float(layer.texture.height),command.colour);
    }
    return image;
}
void blitFrontendCourseInfoPortraits(Texture &image,const FrontendCourseInfoArtwork &art,const FrontendCourseInfoSnapshot &info) {
    if(image.width!=1280||image.height!=960)throw std::runtime_error("Invalid course portrait canvas");
    for(const auto &draw:frontendCourseInfoPortraits(art.labels,info)) {
        const auto &portrait=art.portraits.at(draw.sprite);
        blitFrontendSprite(image,portrait,float(draw.x)*4,float(draw.y)*4,portrait.width*draw.sx*4,portrait.height*draw.sy*4,draw.colour);
    }
}
FrontendHubPanel renderFrontendCourseSelection(const FrontendFonts &fonts,const FrontendCourseInfoArtwork &art,
        const FrontendMenuTheme *theme,const FrontendCourseSelectionSnapshot &state,int selected,float phase) {
    if(state.circuit>=4||!state.count||state.count>7||state.selected>=state.count||
            (selected!=70&&selected!=71&&selected!=35&&selected!=37&&selected!=leagueUpAction&&selected!=leagueDownAction&&
             (selected<firstCourseTileAction||selected>=firstCourseTileAction+7)))
        throw std::runtime_error("Invalid course selection artwork state");
    for(unsigned i=0;i<state.count;++i)if(state.tracks[i]>=25||state.places[i]>3)
        throw std::runtime_error("Invalid course selection course");
    FrontendHubPanel panel;auto blank=[] {Texture t;t.width=1280;t.height=960;t.clampS=t.clampT=true;t.rgba.assign(1280*960*4,0);return t;};
    panel.base=blank();panel.highlight=blank();
    const std::array<std::array<uint8_t,4>,4> circuitColours{{{50,255,255,255},{68,255,62,255},{163,190,17,255},{157,89,32,255}}};
    const std::array<uint8_t,4> cyan{50,255,255,254},gold{163,190,17,254},locked{128,128,128,210},white{255,255,255,255};
    (void)phase;
    auto sprite=[&](Texture &target,const Texture &source,float x,float y,float sx,float sy,std::array<uint8_t,4> colour) {
        blitFrontendSprite(target,source,x*4,y*4,source.width*sx*4,source.height*sy*4,colour);
    };
    FrontendHorizontalAxis axis;axis.leftAlpha=axis.rightAlpha=254;
    for(const auto &d:axis.draws(55,selected==70,selected==71)) {
        const bool focused=d.slot==172||d.slot==175;
        sprite(focused?panel.highlight:panel.base,art.axis.sprites.at(d.sprite),float(d.x),float(d.y),d.sx,d.sy,
            focused?std::array<uint8_t,4>{255,255,255,254}:d.colour);
    }
    auto tileLayer=blank();
    for(unsigned i=0;i<state.count;++i) {
        const float x=55.f+35.f*i;const auto colour=state.playable[i]?circuitColours[state.circuit]:locked;
        const Texture *tile=&art.courseTile;
        if(state.tournament&&state.places[i])tile=&art.courseMedals.at(3-state.places[i]);
        sprite(tileLayer,*tile,x,94,.6666667f,.6666667f,colour);
        clipFrontendSpriteToFrame(tileLayer,art.courseFrame,(x-2)*4,92*4,
            art.courseFrame.width*.6666667f*4,art.courseFrame.height*.6666667f*4);
    }
    blitFrontendSprite(panel.base,tileLayer,0,0,1280,960,white);
    for(unsigned i=0;i<state.count;++i) {
        const float x=55.f+35.f*i;const auto colour=state.playable[i]?circuitColours[state.circuit]:locked;
        // Retail composes the banner behind the frame.  Drawing the frame last
        // keeps both the medal corners and its face from covering the border.
        sprite(panel.base,art.courseFrame,x-2,92,.6666667f,.6666667f,colour);
        if(selected==firstCourseTileAction+int(i))sprite(panel.highlight,art.courseSelected,x-5,89,.6666667f,.6666667f,white);
        if(i==state.selected)sprite(panel.base,art.courseSelected,x-5,89,.6666667f,.6666667f,cyan);
    }
    std::vector<FrontendFinishCommand> commands;
    auto text=[&](int x,int y,std::array<uint8_t,4> colour,std::string value) {
        FrontendFinishCommand c;c.x=x;c.y=y;c.colour=colour;c.text=std::move(value);commands.push_back(std::move(c));
    };
    text(160,24,cyan,"~f4~s~c"+(state.tournament?art.labels.tournament:art.labels.freePlay));
    text(160,34,circuitColours[state.circuit],"~f4~s~c"+art.labels.circuits[state.circuit]);
    text(160,54,{0,255,0,255},"~f4~s~c"+art.labels.tracks[state.tracks[state.selected]]);
    unsigned unlocked=0;
    for(unsigned i=0;i<state.count;++i) {
        unlocked+=state.playable[i];const int x=60+int(i)*35;const auto colour=state.playable[i]?circuitColours[state.circuit]:locked;
        text(x,109,colour,"~f4~s"+std::to_string(i+1));text(x+7,111,colour,"~f4~s"+art.labels.race);
        if(state.tournament&&!state.playable[i])text(x+7,151,locked,"~f4~s~c"+art.labels.fourth);
    }
    text(160,178,gold,"~f4~s~c"+std::to_string(unlocked)+" / "+std::to_string(state.count)+" UNLOCKED");
    text(160,190,state.playable[state.selected]?cyan:locked,
        std::string("~f4~s~c")+(state.playable[state.selected]?"AVAILABLE":"LOCKED"));
    const auto textLayer=renderFrontendCourseWinnings(fonts,commands);
    blitFrontendSprite(panel.base,textLayer,0,0,1280,960,white);
    std::array<int,4> okRect{504,368,616,428},backRect{0,404,184,460};
    if(theme) {
        const auto &ok=theme->image(1016);
        blitFrontendSprite(panel.base,ok,520*2.f,380*2.f,ok.width*2.f,ok.height*2.f,white);
        if(selected==35) {
            const auto &focus=theme->image(1017);
            blitFrontendSprite(panel.highlight,focus,520*2.f,380*2.f,focus.width*2.f,focus.height*2.f,white);
        }
        const auto back=renderFrontendWidgetArtwork(*theme,frontendButtonFrame(*theme,{0,420,179,444},0x1020000,false));
        blitFrontendSprite(panel.base,back,0,0,1280,960,white);
        if(selected==37) {
            const auto focus=renderFrontendWidgetArtwork(*theme,frontendButtonFrame(*theme,{0,420,179,444},0x1020000,true));
            blitFrontendSprite(panel.highlight,focus,0,0,1280,960,white);
        }
        panel.hitRects={{8*4,32*4,58*4,78*4},{228*4,32*4,312*4,78*4},
            {520*2,380*2,(520+ok.width)*2,(380+ok.height)*2},{0,420*2,180*2,445*2}};
        okRect={520,380,520+ok.width-1,380+ok.height-1};backRect={0,420,179,444};
    } else panel.hitRects={{8*4,32*4,58*4,78*4},{228*4,32*4,312*4,78*4},
        {252*4,184*4,308*4,214*4},{0,202*4,92*4,230*4}};
    // The upper league cap begins at y73. Keep the broad horizontal-arrow
    // hitboxes out of that cap so its top edge changes league, not course.
    panel.hitRects[0][3]=panel.hitRects[1][3]=73*4;
    // Retail CourseSelectionMenu calls swrRace_DrawScrollbar(45,84,30).
    // Restore all four source sprites and the lower cap's vertical flip.
    FrontendResultsScrollbar league;league.upAlpha=league.downAlpha=254;
    const uint32_t held=selected==leagueUpAction?0x4000:selected==leagueDownAction?0x8000:0;
    for(const auto &d:league.draws(true,true,held,45,84,30)) {
        auto image=art.leagueScrollbar.at(d.sprite);
        if(d.slot>=180&&d.slot<=182) {
            const int stride=image.width*4;
            for(int y=0;y<image.height/2;++y)std::swap_ranges(image.rgba.begin()+y*stride,image.rgba.begin()+(y+1)*stride,image.rgba.begin()+(image.height-1-y)*stride);
        }
        sprite(d.slot==179||d.slot==182?panel.highlight:panel.base,image,float(d.x),float(d.y),d.sx,d.sy,d.colour);
    }
    for(int y:{73,129})panel.hitRects.push_back({18*4,y*4,(18+art.leagueScrollbar[1].width)*4,(y+art.leagueScrollbar[1].height)*4});
    for(unsigned i=0;i<state.count;++i) {
        const int x=53+35*int(i);
        panel.hitRects.push_back({x*4,92*4,x*4+int(art.courseFrame.width*8/3),92*4+int(art.courseFrame.height*8/3)});
    }
    blitFrontendButtonLabel(selected==35?panel.highlight:panel.base,fonts,"OK",6,okRect,
        selected==35?white:cyan);
    blitFrontendButtonLabel(selected==37?panel.highlight:panel.base,fonts,"BACK",6,backRect,
        selected==37?white:cyan);
    return panel;
}
void fitFrontendTowerPanel(FrontendHubPanel &panel,const TowerMenuCalibration &calibration,TowerPanelLayout layout) {
    constexpr int inset=(towerMenuHeight-960)/2;
    int leftFooter=960,rightFooter=960;
    if(layout==TowerPanelLayout::CourseInfo)for(const auto &r:panel.hitRects) {
        auto &edge=r[0]>=720?rightFooter:leftFooter;edge=std::min(edge,r[1]);
    }
    auto shift=[&](int x,int y) {
        // Course tiles follow the upper selection band as one unit. CourseInfo's
        // portraits stay intact between its heading and lower option rows.
        const int top=layout==TowerPanelLayout::Hub?160:layout==TowerPanelLayout::Selection?(x<220?700:640):340;
        const int bottom=layout==TowerPanelLayout::Hub?240:
            layout==TowerPanelLayout::CourseInfo?(x>=720?rightFooter:leftFooter):(x<220?700:640);
        return y<top?calibration.header:y>=bottom?calibration.footer:0;
    };
    for(auto *image:{&panel.base,&panel.highlight}) {
        if(image->width!=1280||image->height!=960)throw std::runtime_error("Invalid tower menu canvas");
        std::vector<uint8_t> pixels(size_t(1280)*towerMenuHeight*4,0);
        for(int y=0;y<960;++y)for(int x=0;x<1280;++x) {
            const auto src=(size_t(y)*1280+x)*4;
            if(!image->rgba[src+3])continue;
            const int destY=y+inset+shift(x,y);
            std::copy_n(image->rgba.data()+src,4,pixels.data()+(size_t(destY)*1280+x)*4);
        }
        image->height=towerMenuHeight;image->rgba=std::move(pixels);
    }
    for(auto &r:panel.hitRects) {
        const int delta=shift((r[0]+r[2])/2,(r[1]+r[3])/2);
        if(shift(r[0],r[1])!=delta||shift(r[2]-1,r[3]-1)!=delta)
            throw std::runtime_error("Tower layout splits an interactive control");
        r[1]+=delta;r[3]+=delta;
    }
}
FrontendHubPanel renderFrontendRacerSelection(const FrontendFonts &fonts,const FrontendHorizontalAxisArtwork &axisArt,
        const FrontendMenuTheme *theme,const std::string &pilot,int selected,float phase,const std::string &status,bool towerLayout,const TowerMenuCalibration &calibration) {
    if(pilot.empty()||pilot.size()>64||pilot.find_first_of("\r\n~")!=std::string::npos||
            (selected!=70&&selected!=71&&selected!=39&&selected!=37))
        throw std::runtime_error("Invalid racer selection artwork state");
    FrontendHubPanel panel;
    for(auto *image:{&panel.base,&panel.highlight}) {
        image->width=1280;image->height=960;image->clampS=image->clampT=true;
        image->rgba.assign(size_t(1280)*960*4,0);
    }
    (void)phase;
    auto sprite=[&](Texture &target,const Texture &source,float x,float y,float sx,float sy,std::array<uint8_t,4> colour) {
        blitFrontendSprite(target,source,x*4,y*4,source.width*sx*4,source.height*sy*4,colour);
    };
    FrontendHorizontalAxis axis;axis.leftAlpha=axis.rightAlpha=254;
    for(const auto &d:axis.draws(55,selected==70,selected==71)) {
        const bool focused=d.slot==172||d.slot==175;
        sprite(focused?panel.highlight:panel.base,axisArt.sprites.at(d.sprite),float(d.x),float(d.y),d.sx,d.sy,
            focused?std::array<uint8_t,4>{255,255,255,254}:d.colour);
    }
    auto label=[&](Texture &target,const std::string &value,unsigned slot,int x,int y,std::array<uint8_t,3> colour,bool centered=true) {
        const auto &font=fonts.at(slot);int ascent=0;for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        float left=x*4.f;if(centered)left-=font.width(value)*2.f;const float top=(y-ascent)*4.f;
        draw(target,font,value,left+4,top+4,4,{0,0,0});draw(target,font,value,left,top,4,colour);
    };
    if(!towerLayout)label(panel.base,"SELECT VEHICLE",4,160,25,{50,255,255});
    label(panel.base,pilot,4,160,42,{0,255,0});
    std::array<int,4> okRect{504,368,616,428},backRect{0,404,184,460};
    if(theme) {
        const auto &button=theme->image(1016);
        // The retail OK widget is authored in the 640x480 UI coordinate space.
        blitFrontendSprite(panel.base,button,520*2.f,380*2.f,button.width*2.f,button.height*2.f,{255,255,255,255});
        if(selected==39) {
            const auto &focus=theme->image(1017);
            blitFrontendSprite(panel.highlight,focus,520*2.f,380*2.f,focus.width*2.f,focus.height*2.f,{255,255,255,255});
        }
        panel.hitRects.push_back({520*2,380*2,(520+button.width)*2,(380+button.height)*2});
        const auto back=renderFrontendWidgetArtwork(*theme,frontendButtonFrame(*theme,{0,420,179,444},0x1020000,false));
        blitFrontendSprite(panel.base,back,0,0,1280,960,{255,255,255,255});
        if(selected==37) {
            const auto focus=renderFrontendWidgetArtwork(*theme,frontendButtonFrame(*theme,{0,420,179,444},0x1020000,true));
            blitFrontendSprite(panel.highlight,focus,0,0,1280,960,{255,255,255,255});
        }
        panel.hitRects.push_back({0,420*2,180*2,445*2});
        okRect={520,380,520+button.width-1,380+button.height-1};backRect={0,420,179,444};
    } else {
        panel.hitRects.push_back({252*4,184*4,308*4,214*4});
        panel.hitRects.push_back({0,202*4,92*4,230*4});
    }
    const auto cyan=frontendHubRowColour(false,0);
    blitFrontendButtonLabel(selected==39?panel.highlight:panel.base,fonts,"OK",6,okRect,
        selected==39?std::array<uint8_t,4>{255,255,255,255}:cyan);
    blitFrontendButtonLabel(selected==37?panel.highlight:panel.base,fonts,"BACK",6,backRect,
        selected==37?std::array<uint8_t,4>{255,255,255,255}:cyan);
    // Pointer order is left, right, OK and Back, matching App's action order.
    panel.hitRects.insert(panel.hitRects.begin(),{{8*4,32*4,58*4,78*4},{228*4,32*4,312*4,78*4}});
    if(!status.empty())label(panel.base,status.substr(0,96),4,160,226,{255,225,0});
    if(towerLayout)fitFrontendTowerPanel(panel,calibration);
    return panel;
}
FrontendProfilePanel renderFrontendStartPanel(const FrontendProfileAssets &assets,const FrontendStartLabels &labels,
        const FrontendTitleFrame &frame,unsigned selected,bool alternate,unsigned layer,int pressed) {
    if(selected>=5||layer>3||labels.widgets.size()!=34)throw std::runtime_error("Invalid original start panel");
    FrontendProfilePanel panel;auto &out=panel.texture;auto &highlight=panel.highlight;
    for(auto *image:{&out,&highlight}) {image->width=1280;image->height=960;image->clampS=image->clampT=true;image->rgba.assign(size_t(1280)*960*4,0);}
    for(const auto &d:layer?std::vector<FrontendTitleSprite>{}:frame.sprites) {
        if(d.slot<77||d.slot>84)throw std::runtime_error("Invalid start sprite slot");const auto &image=assets.title.sprites.at(d.slot-77);
        blitFrontendSprite(out,image,d.x*2.f,d.y*2.f,image.width*d.sx*2,image.height*d.sy*2,d.colour);
    }
    unsigned button=0;
    for(const auto &w:labels.widgets) {
        if(layer==1&&w.id>=10026||layer==2&&w.id!=10026||layer==3&&w.id!=10027)continue;
        const bool team=w.id>=10000&&w.id<=10025;
        if(team!=alternate&&w.id<10026)continue;
        if(w.id==10026&&!frame.overlays[0]||w.id==10027&&!frame.overlays[1])continue;
        const bool isButton=w.kind==FrontendProfileWidget::Kind::Button,active=isButton&&button==selected;
        if(isButton) {
            const auto image=renderFrontendWidgetArtwork(assets.theme,frontendButtonFrame(assets.theme,w.rect,w.flags,false));
            blitFrontendSprite(out,image,0,0,1280,960,{255,255,255,255});
            if(active&&int(button)!=pressed) {
                const auto focus=renderFrontendWidgetArtwork(assets.theme,frontendButtonFrame(assets.theme,w.rect,w.flags,true));
                blitFrontendSprite(highlight,focus,0,0,1280,960,{255,255,255,255});
            }
            panel.hitRects.push_back({w.rect[0]*2,w.rect[1]*2,(w.rect[2]+1)*2,(w.rect[3]+1)*2});panel.actions.push_back(int(w.id));++button;
        }
        const auto colour=active?std::array<uint8_t,4>{255,255,255,255}:std::array<uint8_t,4>{183,245,255,255};
        if(isButton)blitFrontendButtonLabel(active&&int(button-1)!=pressed?highlight:out,assets.fonts,w.text,unsigned(w.font),w.rect,colour);
        else {
            const auto &font=assets.fonts.at(unsigned(w.font));int x=w.rect[0],y=w.rect[1];
            if(w.flags&0x10000)x=(640-font.width(w.text))/2;if(w.font==6)y+=6;
            FrontendFinishCommand command;command.text="~f"+std::to_string(w.font)+w.text;command.colour=colour;
            for(const auto &layer:renderFrontendTextLayers(assets.fonts,{command}))
                blitFrontendSprite(out,layer.texture,(x+layer.offsetX)*2.f,(y+layer.offsetY)*2.f,
                    layer.texture.width*.5f,layer.texture.height*.5f,colour);
        }
    }return panel;
}
FrontendProfilePanel renderFrontendDialogPanel(const FrontendProfileAssets &assets,const std::string &title,
        const std::string &message,const std::vector<std::string> &labels,unsigned selected,int pressed) {
    if(selected>=labels.size())throw std::runtime_error("Invalid dialog focus");
    const auto layout=frontendDialogLayout(assets.fonts,title,message,labels);
    FrontendProfilePanel panel;
    const FrontendWidgetSprite background{0,1009,layout.rect,1,0,{0,0,0,130},0,0};
    panel.texture=renderFrontendWidgetArtwork(assets.theme,{background});auto &out=panel.texture;
    const auto frame=renderFrontendWidgetArtwork(assets.theme,frontendPanelFrame(assets.theme,layout.messageRect,false,false));
    blitFrontendSprite(out,frame,0,0,1280,960,{255,255,255,255});
    auto text=[&](unsigned font,const std::string &value,int x,int y,std::array<uint8_t,4> colour,std::array<int,4> clip={0,0,1280,960}) {
        FrontendFinishCommand command;command.text="~f"+std::to_string(font)+value;command.colour=colour;
        if(font==6)y+=6;
        for(const auto &layer:renderFrontendTextLayers(assets.fonts,{command}))
            blitFrontendSprite(out,layer.texture,(x+layer.offsetX)*2.f,(y+layer.offsetY)*2.f,layer.texture.width*.5f,layer.texture.height*.5f,colour,clip);
    };
    text(6,title,layout.titlePoint[0],layout.titlePoint[1],{183,245,255,255});
    for(unsigned i=0;i<layout.lines.size();++i)text(0,layout.lines[i],layout.linePoints[i][0],layout.linePoints[i][1],{183,245,255,255},{layout.contentRect[0]*2,(layout.contentRect[1]-2)*2,(layout.contentRect[2]+1)*2,(layout.contentRect[3]+3)*2});
    for(unsigned i=0;i<layout.buttons.size();++i) {
        const auto &button=layout.buttons[i];const auto &r=button.rect;
        const auto art=renderFrontendWidgetArtwork(assets.theme,frontendButtonFrame(assets.theme,r,button.flags,i==selected&&int(i)!=pressed));
        blitFrontendSprite(out,art,0,0,1280,960,{255,255,255,255});
        const int x=r[0]+(r[2]-r[0]+1-assets.fonts[0].width(button.text))/2;
        const int y=r[1]+(r[3]-r[1]+1-frontendWidgetTextHeight(assets.fonts[0],button.text))/2;
        text(0,button.text,x,y,i==selected?std::array<uint8_t,4>{255,255,255,255}:std::array<uint8_t,4>{183,245,255,255});
        panel.hitRects.push_back({r[0]*2,r[1]*2,(r[2]+1)*2,(r[3]+1)*2});panel.actions.push_back(int(i));
    }
    return panel;
}
FrontendProfilePanel renderFrontendProfilePanel(const FrontendProfileAssets &assets,const FrontendProfileView &view) {
    if(view.entries.size()>65535||view.selected>=(view.nameEntry?5:view.entries.size()+6)||view.first>view.entries.size())throw std::runtime_error("Invalid profile view");
    const auto &fonts=assets.fonts;const auto &theme=assets.theme;const auto &labels=assets.labels;
    FrontendProfilePanel panel;auto &out=panel.texture;out.width=1280;out.height=960;out.clampS=out.clampT=true;out.rgba.assign(size_t(1280)*960*4,0);
    auto &highlight=panel.highlight;highlight.width=1280;highlight.height=960;highlight.clampS=highlight.clampT=true;highlight.rgba.assign(size_t(1280)*960*4,0);
    blitFrontendSprite(out,assets.title.sprites[1],0,0,1280,960,{255,255,255,254});
    FrontendTitleTimeline logo;logo.slide=logo.episode=logo.racer=0;
    for(const auto &d:logo.frame(0x2736).sprites)if(d.slot>=81) {
        const auto &image=assets.title.sprites.at(d.slot-77);blitFrontendSprite(out,image,d.x*2.f,d.y*2.f,image.width*2.f,image.height*2.f,d.colour);
    }
    if(view.removeName) {
        // Source ShowConfirmDialog hides the entire parent UI tree. Keep the
        // independent backdrop/logo, plus native asynchronous-save guidance.
        std::string escaped;for(char ch:*view.removeName){escaped+=ch;if(ch=='~')escaped+='~';}
        auto message=labels.removePrompt;const auto at=message.find("%s");if(at!=std::string::npos)message.replace(at,2,escaped);
        const auto dialog=renderFrontendDialogPanel(assets,"",message,{labels.yes,labels.no},view.selected,view.pressed);
        blitFrontendSprite(out,dialog.texture,0,0,1280,960,{255,255,255,255});
        panel.hitRects=dialog.hitRects;panel.actions=dialog.actions;
        if(!view.status.empty()) {
            int ascent=0;for(const auto &g:fonts[4].glyphs)ascent=std::max(ascent,g.offsetY);
            draw(out,fonts[4],view.status.substr(0,58),195*2.f,(430-ascent)*2.f,2,{255,225,0});
        }
        return panel;
    }
    const auto layout=frontendProfileLayout(fonts,theme,labels);std::vector<FrontendWidgetSprite> commands,focusCommands;
    auto add=[&](std::vector<FrontendWidgetSprite> draws){commands.insert(commands.end(),draws.begin(),draws.end());};
    auto focus=[&](std::vector<FrontendWidgetSprite> draws){focusCommands.insert(focusCommands.end(),draws.begin(),draws.end());};
    add(frontendPanelFrame(theme,layout[0].rect,false,false));
    if(view.nameEntry)add(frontendPanelFrame(theme,layout[1].rect,true,false));
    auto buttonAction=[&](unsigned widget){return view.nameEntry?(widget==5?4:widget==6?3:-1):int(view.entries.size()+widget-3);};
    for(unsigned i=3;i<7;++i) {
        add(frontendButtonFrame(theme,layout[i].rect,layout[i].flags,false));
        if(buttonAction(i)==int(view.selected)&&buttonAction(i)!=view.pressed) {
            auto selected=frontendButtonFrame(theme,layout[i].rect,layout[i].flags,true);
            // Retail's OK button changes to the separately loaded selected
            // sprite through UI sprite state rather than frame geometry.
            if(layout[i].flags==0x200000&&!selected.empty())selected.front().image=1017;
            focus(std::move(selected));
        }
    }
    if(!view.nameEntry&&view.selected<view.entries.size()) {
        auto selected=frontendPanelFrame(theme,layout[0].rect,false,true);
        selected.erase(std::remove_if(selected.begin(),selected.end(),[](const auto &sprite){return sprite.slot<9;}),selected.end());
        focus(std::move(selected));
    }
    const auto artwork=renderFrontendWidgetArtwork(theme,commands);blitFrontendSprite(out,artwork,0,0,1280,960,{255,255,255,255});
    const auto focusArtwork=renderFrontendWidgetArtwork(theme,focusCommands);blitFrontendSprite(highlight,focusArtwork,0,0,1280,960,{255,255,255,255});
    auto literal=[&](Texture &target,const std::string &text,unsigned slot,int x,int y,std::array<uint8_t,3> colour,bool shadow=false) {
        const auto &font=fonts.at(slot);int ascent=0;for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        // Original UI uses ~F (half-scale) in the320x240 sprite design
        // space, so these remain640x480 coordinates, including font6's +6.
        if(shadow)draw(target,font,text,(x+1)*2.f,(y+1-ascent)*2.f,2,{0,0,0});
        draw(target,font,text,x*2.f,(y-ascent)*2.f,2,colour);
    };
    auto known=[&](Texture &target,std::string text,unsigned font,std::array<int,4> rect,bool center,std::array<uint8_t,3> colour) {
        const auto height=frontendWidgetTextHeight(fonts[font],text);bool shadow=false;std::string plain;
        for(size_t i=0;i<text.size();++i){if(text[i]=='~'&&i+1<text.size()&&text[i+1]=='s'){shadow=!shadow;++i;}else plain+=text[i];}
        int x=rect[0],y=rect[1];if(center){x+=(rect[2]-fonts[font].width(text)-rect[0]+1)/2;y+=(rect[3]-height-rect[1]+1)/2;}
        literal(target,plain,font,x,y+(font==6?6:0),colour,shadow);
    };
    auto clippedLiteral=[&](Texture &target,const std::string &text,unsigned font,int x,int y,std::array<uint8_t,3> colour,std::array<int,4> clip) {
        auto saved=std::move(target);target.width=1280;target.height=960;target.clampS=target.clampT=true;target.rgba.assign(size_t(1280)*960*4,0);
        literal(target,text,font,x,y,colour);
        for(int py=std::max(0,clip[1]*2);py<std::min(960,clip[3]*2);++py)for(int px=std::max(0,clip[0]*2);px<std::min(1280,clip[2]*2);++px) {
            const auto at=(size_t(py)*1280+px)*4;const auto *s=&target.rgba[at];auto *d=&saved.rgba[at];const unsigned alpha=s[3],total=alpha*255+d[3]*(255-alpha);
            if(total)for(unsigned c=0;c<3;++c)d[c]=uint8_t((s[c]*alpha*255+d[c]*d[3]*(255-alpha))/total);d[3]=uint8_t((total+127)/255);
        }target=std::move(saved);
    };
    for(unsigned i=3;i<7;++i) {
        const auto &w=layout[i];const bool selected=buttonAction(i)==int(view.selected);
        known(selected?highlight:out,w.text,unsigned(w.font),w.rect,true,
            selected?std::array<uint8_t,3>{255,255,255}:std::array<uint8_t,3>{183,245,255});
        if(buttonAction(i)>=0){panel.hitRects.push_back({w.rect[0]*2,w.rect[1]*2,(w.rect[2]+1)*2,(w.rect[3]+1)*2});panel.actions.push_back(buttonAction(i));}
    }
    std::string current=labels.none;for(const auto &p:view.entries)if(p.id==view.active)current=p.name.empty()?labels.none:p.name;
    // Names are literal data: they must never become formatting instructions.
    auto format=[&](std::string pattern,const std::string &name){const auto at=pattern.find("%s");if(at!=std::string::npos)pattern.replace(at,2,name);return pattern;};
    if(!view.nameEntry)literal(out,format(labels.currentFormat,current),6,195,370,{255,225,0});
    int y=166;
    for(unsigned i=view.first;i<view.entries.size()&&y<313;++i) {
        const auto &entry=view.entries[i];const auto text=entry.name.empty()?std::string("(unnamed racer ")+std::to_string(entry.id)+")":entry.name;
        const int height=std::max(1,frontendWidgetTextHeight(fonts[0],text));
        // Render to a temporary row to apply the original list's clip bounds;
        // names, including imported32character names, cannot cover the buttons.
        const bool focused=!view.nameEntry&&i==view.selected,active=entry.id==view.active;
        if(active&&!view.nameEntry) {
            Texture pixel;pixel.width=pixel.height=1;pixel.rgba={255,255,255,255};
            const std::array<uint8_t,4> gold{255,180,64,255};
            const int top=(y-2)*2,bottom=std::min(315,y+height+2)*2;
            blitFrontendSprite(out,pixel,424,top,430,2,gold);
            blitFrontendSprite(out,pixel,424,bottom,430,2,gold);
            blitFrontendSprite(out,pixel,424,top,2,bottom-top,gold);
            blitFrontendSprite(out,pixel,852,top,2,bottom-top,gold);
        }
        clippedLiteral(focused?highlight:out,text,0,215,y,focused?std::array<uint8_t,3>{255,255,255}:
            active?std::array<uint8_t,3>{255,100,0}:std::array<uint8_t,3>{183,245,255},
            {215,std::max(164,y),425,std::min(316,y+height+1)});
        if(!view.nameEntry){panel.hitRects.push_back({430,std::max(328,y*2),850,std::min(632,(y+height+5)*2)});panel.actions.push_back(int(i));}y+=height+5;
    }
    if(frontendProfileScrollVisible(fonts,view)) {
        const bool focused=!view.nameEntry&&(view.selected==view.entries.size()+4||view.selected==view.entries.size()+5);
        const auto draws=frontendProfileScroll(theme,392,151,178,focused);
        const auto art=renderFrontendWidgetArtwork(theme,draws);blitFrontendSprite(out,art,0,0,1280,960,{255,255,255,255});
        if(!view.nameEntry)for(unsigned i=0;i<2;++i) {
            const auto &r=draws[i?3:1].rect;
            // The visible caps take priority over overlapping roster-row targets.
            panel.hitRects.insert(panel.hitRects.begin()+4+i,{r[0]*2,r[1]*2,(r[2]+1)*2,(r[3]+1)*2});
            panel.actions.insert(panel.actions.begin()+4+i,int(view.entries.size()+4+i));
        }
    }
    if(view.nameEntry) {
        const auto &entry=*view.nameEntry;const auto rect=layout[1].rect;auto geometry=frontendProfileNameGeometry(fonts,entry.draft,rect);
        // Keep long24character names visible in the VR field; input remains
        // literal and the stored name is never shortened by display scrolling.
        const int shift=std::max(0,geometry.caret[0]-(rect[2]-24));geometry.caret[0]-=shift;panel.caret=geometry.caret;
        clippedLiteral(out,entry.draft,0,geometry.textX-shift,geometry.textY,{255,100,0},{rect[0]+24,rect[1]+4,rect[2]-23,rect[3]-2});
        // Without a picker character, the headset's own keyboard edits the name.
        const bool typed=entry.character.empty();
        const std::array<std::string,3> keys{typed?"Type name":"Add: "+entry.character,"Delete last","Clear name"};
        for(unsigned i=0;i<(typed?1u:3u);++i) {
            const std::array<int,4> key{45,245+int(i)*30,192,265+int(i)*30};
            const auto art=renderFrontendWidgetArtwork(theme,frontendButtonFrame(theme,key,0x100000,false));
            blitFrontendSprite(out,art,0,0,1280,960,{255,255,255,255});
            known(view.selected==i?highlight:out,keys[i],0,key,true,view.selected==i?std::array<uint8_t,3>{255,255,255}:std::array<uint8_t,3>{183,245,255});
            if(view.selected==i) {
                const auto selected=renderFrontendWidgetArtwork(theme,frontendButtonFrame(theme,key,0x100000,true));
                blitFrontendSprite(highlight,selected,0,0,1280,960,{255,255,255,255});
            }
            panel.hitRects.push_back({key[0]*2,key[1]*2,(key[2]+1)*2,(key[3]+1)*2});panel.actions.push_back(int(i));
        }
    }
    if(!view.status.empty())literal(out,view.status.substr(0,58),4,195,430,{255,225,0});
    return panel;
}
FrontendTextPanel renderFrontendTextPanel(const FrontendFonts &fonts,const std::string &text,bool hub) {
    std::vector<Line> headings,actions,help;std::istringstream input(text);std::string original;bool title=true;int option=-1;
    while(std::getline(input,original)) {
        const bool selected=!original.empty()&&original.front()=='>';
        const bool actionable=selected||original.rfind("  ",0)==0;if(actionable)++option;
        if(actionable)actions.push_back({original.substr(2),selected,false,option});
        else if(!original.empty())(option<0?headings:help).push_back({original,false,title,-1});
        title=false;
    }
    FrontendTextPanel panel;auto &image=panel.texture;image.width=image.height=1024;
    image.rgba.assign(1024*1024*4,0);image.clampS=image.clampT=true;
    panel.hitRegions.resize((option+1)*2,-1);
    auto band=[&](int top,int bottom,unsigned alpha) {
        for(int y=top;y<bottom;++y)for(int x=24;x<1000;++x) {
            auto *p=&image.rgba[(y*1024+x)*4];p[0]=8;p[1]=14;p[2]=18;p[3]=uint8_t(alpha);
        }
    };
    auto centered=[&](const Line &line,float y,float preferred,unsigned slot,std::array<uint8_t,3> colour) {
        const auto &font=fonts[slot];const int width=font.width(line.text);
        const float scale=std::min(preferred,940.f/std::max(1,width));
        const float x=(1024-width*scale)*.5f;
        draw(image,font,line.text,x+2,y+2,scale,{0,0,0});
        draw(image,font,line.text,x,y,scale,colour);
    };
    // Keep the central hologram window completely clear; headers and action
    // rows have their own faint backplates for contrast against moving scenery.
    for(unsigned i=0;i<std::min<size_t>(3,headings.size());++i) {
        const int y=24+int(i)*66;band(y-6,y+54,150);
        centered(headings[i],float(y),i==0?1.8f:3.5f,i==0?6:0,i==1?std::array<uint8_t,3>{100,255,130}:std::array<uint8_t,3>{225,232,242});
    }
    if(actions.size()>(hub?11u:6u))throw std::runtime_error("Too many front-end actions");
    const int spacing=hub?60:actions.size()==6?54:actions.size()==5?58:actions.size()==4?60:64;
    for(unsigned i=0;i<actions.size();++i) {
        const int y=hub?244+int(i)*60:actions.size()==6?600+int(i)*54:actions.size()==5?640+int(i)*58:(actions.size()==4?704:730)+int(i)*(actions.size()==4?60:64);
        // Contiguous midpoint bands prevent a hover sample from falling into
        // the old five-to-nine pixel dead strips between adjacent choices.
        const int top=y-spacing/2,bottom=y+(spacing+1)/2;band(y-7,y+48,actions[i].selected?210:145);
        centered(actions[i],float(y),actions.size()>=5?3.4f:3.7f,0,actions[i].selected?std::array<uint8_t,3>{255,204,87}:std::array<uint8_t,3>{225,232,242});
        panel.hitRegions[i*2]=top;panel.hitRegions[i*2+1]=bottom;
    }
    if(!help.empty())centered(help.front(),950,3.f,0,{190,210,220});
    return panel;
}
FrontendUtilityPanel renderFrontendShopControls(const FrontendFonts &fonts,const std::string &title,
    const FrontendHorizontalAxisArtwork &art,bool detail,unsigned selected,const std::string &status) {
    FrontendUtilityPanel panel;auto &image=panel.texture;
    image.width=1280;image.height=960;image.clampS=image.clampT=true;
    image.rgba.assign(size_t(image.width)*image.height*4,0);
    panel.hitRects.resize(6,{0,0,0,0});
    auto label=[&](const std::string &text,int x,int y,unsigned fontIndex,bool active) {
        const auto &font=fonts.at(fontIndex);int ascent=0;
        for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        draw(image,font,text,x*4.f-font.width(text)*2.f,(y-ascent)*4.f,4,
            active?std::array<uint8_t,3>{163,190,17}:std::array<uint8_t,3>{50,255,255});
    };
    if(detail) {
        // Slots 116/117 have an 11-pixel outline on a 13-pixel row.
        // Center the ink, excluding the font atlas's transparent padding.
        const auto &font=fonts[0];
        int ascent=0;for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        auto button=[&](unsigned index,const std::string &text,int top) {
            panel.hitRects[index]={219*4,top*4,287*4,(top+13)*4};
            int pen=0,left=1000,right=-1000,upper=1000,lower=-1000;
            for(unsigned char ch:text)if(const auto *g=font.glyph(ch)) {
                if(g->page>=0&&g->u>=0) {
                    const auto &page=font.pages.at(g->page);
                    for(int y=0;y<g->height;++y)for(int x=0;x<g->width;++x) {
                        if(!page.rgba[((g->v+y)*64+g->u+x)*4+3])continue;
                        const int px=pen-g->offsetX+x,py=y-g->offsetY;
                        left=std::min(left,px);right=std::max(right,px+1);
                        upper=std::min(upper,py);lower=std::max(lower,py+1);
                    }
                }
                pen+=g->advance;
            }
            if(lower<=upper)return;
            const float scale=std::min(4.f,28.f/(lower-upper));
            draw(image,font,text,253*4-(left+right)*scale*.5f,
                 (top+5.5f)*4-((upper+lower)*.5f+ascent)*scale,scale,
                 selected==index?std::array<uint8_t,3>{163,190,17}:std::array<uint8_t,3>{50,255,255});
        };
        button(1,"BUY",119);
        button(2,"CANCEL",132);
    } else {
        label(title,160,25,0,false);
        label("[ INSPECT ]",160,42,0,selected==0);
        FrontendHorizontalAxis axis;axis.leftAlpha=axis.rightAlpha=254;
        for(const auto &d:axis.draws(26,selected==4,selected==5)) {
            const auto &sprite=art.sprites.at(d.sprite);
            blitFrontendSprite(image,sprite,d.x*4.f,d.y*4.f,sprite.width*d.sx*4,sprite.height*d.sy*4,d.colour);
        }
        panel.hitRects[0]={58*4,12*4,228*4,48*4};
        panel.hitRects[4]={8*4,8*4,58*4,48*4};
        panel.hitRects[5]={228*4,8*4,312*4,48*4};
    }
    label(status,160,226,4,false);
    return panel;
}
FrontendUtilityPanel renderFrontendSettingsPanel(const FrontendFonts &fonts,const FrontendMenuTheme &theme,
                                                 const std::string &text) {
    std::vector<Line> headings,actions,help;std::istringstream input(text);std::string original;bool title=true;int option=-1;
    while(std::getline(input,original)) {
        const bool selected=!original.empty()&&original.front()=='>';
        const bool actionable=selected||original.rfind("  ",0)==0;if(actionable)++option;
        if(actionable)actions.push_back({original.substr(2),selected,false,option});
        else if(!original.empty())(option<0?headings:help).push_back({original,false,title,-1});
        title=false;
    }
    if(actions.empty()||actions.size()>16)throw std::runtime_error("Invalid VR settings action count");
    FrontendUtilityPanel panel;auto &image=panel.texture;image.width=1280;image.height=960;
    image.rgba.assign(size_t(image.width)*image.height*4,0);image.clampS=image.clampT=true;
    auto textLine=[&](const std::string &value,unsigned slot,float center,float top,float preferred,
                      std::array<uint8_t,3> colour) {
        const auto &font=fonts.at(slot);const int width=std::max(1,font.width(value));
        const float scale=std::min(preferred,1180.f/width);const float x=center-width*scale*.5f;
        draw(image,font,value,x+scale*.5f,top+scale*.5f,scale,{0,0,0});
        draw(image,font,value,x,top,scale,colour);
    };
    const int count=int(actions.size());
    if(!headings.empty())textLine(headings[0].text,6,640,24,2.1f,{255,204,87});
    if(headings.size()>1&&count>6) {
        std::string status=headings[1].text;for(unsigned i=2;i<headings.size();++i)status+=" | "+headings[i].text;
        textLine(status,4,640,count>13?66:78,count>13?1.35f:1.55f,{100,255,130});
    }else {
        if(headings.size()>1)textLine(headings[1].text,4,640,88,2.f,{100,255,130});
        if(headings.size()>2)textLine(headings[2].text,0,640,124,1.8f,{225,232,242});
    }

    const int first=count<=6?174:count<=10?132:count<=13?108:96;
    const int step=std::clamp((456-first)/count,20,48);const int height=std::max(18,step-3);
    std::vector<FrontendWidgetSprite> artwork;
    for(int i=0;i<count;++i) {
        const int top=first+i*step;const std::array<int,4> rect{18,top,621,top+height-1};
        auto frame=frontendButtonFrame(theme,rect,0x10000,actions[i].selected);
        artwork.insert(artwork.end(),frame.begin(),frame.end());
        panel.hitRects.push_back({rect[0]*2,rect[1]*2,(rect[2]+1)*2,(rect[3]+1)*2});
    }
    const auto frames=renderFrontendWidgetArtwork(theme,artwork);
    blitFrontendSprite(image,frames,0,0,1280,960,{255,255,255,255});
    for(int i=0;i<count;++i) {
        const int top=first+i*step;const auto &font=fonts[0];const int width=std::max(1,font.width(actions[i].text));
        const float scale=std::min(2.f,1150.f/width);const float x=(1280-width*scale)*.5f;
        int ascent=0;for(const auto &glyph:font.glyphs)ascent=std::max(ascent,glyph.offsetY);
        const float baseline=(top+height*.5f)*2.f;const float y=baseline-ascent*scale;
        const auto colour=actions[i].selected?std::array<uint8_t,3>{255,255,255}:std::array<uint8_t,3>{183,245,255};
        draw(image,font,actions[i].text,x+2,y+2,scale,{0,0,0});draw(image,font,actions[i].text,x,y,scale,colour);
    }
    if(!help.empty()) {
        std::string footer=help.front().text;for(unsigned i=1;i<help.size();++i)footer+=" | "+help[i].text;
        textLine(footer,4,640,918,1.6f,{183,245,255});
    }
    return panel;
}
FrontendUtilityPanel renderFrontendPausePanel(const FrontendFonts &fonts,const std::string &text) {
    std::vector<Line> headings,actions,help;std::istringstream input(text);std::string original;int option=-1;
    while(std::getline(input,original)) {
        const bool selected=!original.empty()&&original.front()=='>';
        const bool actionable=selected||original.rfind("  ",0)==0;
        if(actionable){++option;actions.push_back({original.substr(2),selected,false,option});}
        else if(!original.empty())(actions.empty()?headings:help).push_back({original,false,headings.empty(),-1});
    }
    if(actions.empty()||actions.size()>23)throw std::runtime_error("Invalid simple menu action count");
    FrontendUtilityPanel panel;auto &image=panel.texture;image.width=1280;image.height=960;
    image.rgba.assign(size_t(image.width)*image.height*4,0);image.clampS=image.clampT=true;
    const auto &font=fonts[4];int ascent=0;for(const auto &glyph:font.glyphs)ascent=std::max(ascent,glyph.offsetY);
    auto line=[&](const std::string &value,int y,float preferred,std::array<uint8_t,3> colour) {
        const int width=std::max(1,font.width(value));const float scale=std::min(preferred,1120.f/width);
        const float x=(1280-width*scale)*.5f,top=y*4.f-ascent*scale;
        draw(image,font,value,x+scale,top+scale,scale,{0,0,0});draw(image,font,value,x,top,scale,colour);
    };
    if(!headings.empty())line(headings.front().text,18,4,{255,204,87});
    if(headings.size()>1&&actions.size()<=10)line(headings[1].text,38,2.5f,{225,232,242});
    const int count=int(actions.size()),step=count>16?9:count>13?11:12;
    const int first=headings.empty()&&count<=5?66:count<=5?72:count<=8?60:count<=10?52:count<=13?42:count<=22?32:28;
    for(unsigned i=0;i<actions.size();++i) {
        // Reserve separate hit areas for all 23 rows on the merged settings panel.
        const int y=first+int(i)*step;
        const auto colour=actions[i].selected?std::array<uint8_t,3>{255,204,87}:std::array<uint8_t,3>{225,232,242};
        line(actions[i].text,y,count>16?3.f:4.f,colour);
        panel.hitRects.push_back({64*4,(y-5)*4,256*4,(y+(count>16?4:7))*4});
    }
    if(!help.empty()&&actions.size()<=10)line(help.front().text,224,2,{183,245,255});
    return panel;
}
FrontendUtilityPanel renderFrontendLanPanel(const FrontendFonts &fonts,const std::string &text) {
    std::string title;std::vector<std::string> information,chat;std::vector<std::pair<std::string,bool>> actions;
    std::istringstream input(text);
    for(std::string line;std::getline(input,line);) {
        const auto mark=line.substr(0,2);
        if(mark==". ")information.push_back(line.substr(2));
        else if(mark=="~ ")chat.push_back(line.substr(2));
        else if(mark=="> "||mark=="  ")actions.push_back({line.substr(2),mark=="> "});
        else if(title.empty())title=line;
    }
    if(actions.empty()||actions.size()>10||information.size()>20||chat.size()>3)throw std::runtime_error("Invalid LAN menu layout");
    FrontendUtilityPanel panel;auto &image=panel.texture;image.width=1280;image.height=960;
    image.rgba.assign(size_t(image.width)*image.height*4,0);image.clampS=image.clampT=true;
    const auto &font=fonts[4];int ascent=0;for(const auto &glyph:font.glyphs)ascent=std::max(ascent,glyph.offsetY);
    auto line=[&](const std::string &value,float y,float preferred,float left,float right,std::array<uint8_t,3> colour) {
        const int width=std::max(1,font.width(value));const float scale=std::min(preferred,(right-left)/width);
        const float x=(left+right-width*scale)*.5f,top=y-ascent*scale;
        draw(image,font,value,x+scale,top+scale,scale,{0,0,0});draw(image,font,value,x,top,scale,colour);
    };
    line(title,72,4,80,1200,{255,204,87});
    // More than ten players share the same space in two columns.
    const bool columns=information.size()>10;const unsigned rows=columns?unsigned(information.size()+1)/2:unsigned(information.size());
    for(unsigned i=0;i<information.size();++i) {
        const float left=columns&&i>=rows?650.f:80.f,right=columns&&i<rows?630.f:1200.f;
        line(information[i],124+float(columns?i%rows:i)*30,columns?2.8f:3.2f,left,right,{183,245,255});
    }
    const float first=std::max(150.f+float(rows)*30,300.f),step=std::min(52.f,(850-float(chat.size())*32-first)/float(actions.size()));
    for(unsigned i=0;i<actions.size();++i) {
        const float y=first+float(i)*step;
        line(actions[i].first,y,std::min(4.f,step/13),80,1200,actions[i].second?std::array<uint8_t,3>{255,204,87}:std::array<uint8_t,3>{225,232,242});
        panel.hitRects.push_back({256,int(y-step*.45f),1024,int(y+step*.5f)});
    }
    for(unsigned i=0;i<chat.size();++i)line(chat[i],920-float(chat.size()-1-i)*34,3.f,80,1200,{225,232,242});
    return panel;
}
FrontendStatComparison frontendUpgradeComparison(const PodStats &base,const CareerProfile &profile,int category,unsigned level,unsigned health) {
    if(category< -1||category>6||level>5||health>255)throw std::runtime_error("Invalid upgrade preview");
    FrontendStatComparison result;result.base=frontendStatBars(base);
    result.current=result.preview=frontendStatBars(upgradedPodStats(base,profile));result.changed=category;
    if(category>=0){auto preview=profile;preview.levels[category]=uint8_t(level);preview.health[category]=uint8_t(health);result.preview=frontendStatBars(upgradedPodStats(base,preview));}
    return result;
}
FrontendHubPanel renderFrontendHub(const FrontendFonts &fonts,const FrontendHubLabels &labels,const std::vector<FrontendHubAction> &actions,unsigned selected,const std::string &footer) {
    if(actions.empty()||actions.size()>8||selected>=actions.size())throw std::runtime_error("Invalid original main-menu layout");
    FrontendHubPanel panel;
    for(auto *image:{&panel.base,&panel.highlight}) {
        image->width=1280;image->height=960;image->clampS=image->clampT=true;image->rgba.assign(1280*960*4,0);
    }
    auto label=[&](Texture &image,const FrontendHubLabel &text,int x,int y,std::array<uint8_t,3> colour) {
        const auto &font=fonts.at(text.font);float left=x*4.f;
        if(text.centered)left-=(font.width(text.text)/2)*4.f;
        int ascent=0;for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        const float top=(y-ascent)*4.f;
        if(text.shadow)draw(image,font,text.text,left+4,top+4,4,{0,0,0});
        draw(image,font,text.text,left,top,4,colour);
    };
    label(panel.base,labels.title,160,25,{255,255,255});
    for(unsigned row=0;row<actions.size();++row) {
        const auto &text=labels.actions.at(unsigned(actions[row]));
        label(row==selected?panel.highlight:panel.base,text,60,80+row*10,row==selected?std::array<uint8_t,3>{255,255,255}:std::array<uint8_t,3>{50,255,255});
        const auto &font=fonts.at(text.font);int ascent=0;for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        const int top=80+int(row)*10-ascent;
        panel.hitRects.push_back({60*4,top*4,(60+font.width(text.text))*4,(top+10)*4});
    }
    std::istringstream lines(footer);std::string line;int y=200;
    while(std::getline(lines,line)&&y<=230) {
        const auto &font=fonts[4];const float scale=std::min(4.f,1200.f/std::max(1,font.width(line)));
        const float left=(1280-font.width(line)*scale)*.5f;
        draw(panel.base,font,line,left+scale,y*4.f+scale,scale,{0,0,0});
        draw(panel.base,font,line,left,y*4.f,scale,{50,255,255});y+=12;
    }
    return panel;
}
uint8_t frontendStatDifferenceAlpha(uint32_t random) {
    return uint8_t(int(double(random&0x7fffffff)*4.656612873077393e-10*155.+100.));
}
FrontendResultsPanel renderFrontendResults(const FrontendFonts &fonts,const FrontendResultsArtwork &art,
        const std::vector<FrontendResultEntry> &entries,int localPlace,const std::string &profile,int prize) {
    std::vector<unsigned> pilots;for(const auto &entry:entries)pilots.push_back(entry.pilot);
    const auto layout=frontendResultsRows(pilots,localPlace,0);
    if(profile.size()>32||profile.find_first_of("\r\n~")!=std::string::npos||prize<0)
        throw std::runtime_error("Invalid results profile/reward");
    FrontendResultsPanel panel;
    auto blank=[](int height){Texture t;t.width=1280;t.height=height;t.clampS=t.clampT=true;t.rgba.assign(size_t(1280)*height*4,0);return t;};
    panel.base=blank(960);
    auto text=[&](Texture &image,unsigned fontIndex,const std::string &value,int x,int y,
                  const std::array<uint8_t,3> &colour,int alignment) {
        const auto &font=fonts.at(fontIndex);int ascent=0;for(const auto &glyph:font.glyphs)ascent=std::max(ascent,glyph.offsetY);
        const int width=font.width(value);if(alignment==1)x-=width/2;else if(alignment==2)x-=width;
        draw(image,font,value,x*4.f+4,(y-ascent)*4.f+4,4,{0,0,0});
        draw(image,font,value,x*4.f,(y-ascent)*4.f,4,colour);
    };
    text(panel.base,0,art.labels.title,160,20,{255,255,255},1);
    if(prize) {
        auto label=art.labels.prize;const auto at=label.find("%d");
        if(at==std::string::npos)throw std::runtime_error("Invalid prize label");
        label.replace(at,2,std::to_string(prize));text(panel.base,0,label,135,205,{255,255,255},1);
    }
    for(unsigned i=0;i<entries.size();++i) {
        const auto &entry=entries[i];const auto &row=layout[i];const auto &portrait=art.portraits.at(entry.pilot);
        if(entry.position< -1||entry.position>20||!std::isfinite(entry.totalTime))throw std::runtime_error("Invalid result entry");
        auto image=blank(256);const std::array<uint8_t,3> colour{row.colour[0],row.colour[1],row.colour[2]};
        blitFrontendSprite(image,portrait,120,64,portrait.width*2.f,portrait.height*2.f,{255,255,255,255});
        text(image,0,std::to_string(entry.position)+":",row.positionX,26,colour,2);
        text(image,4,art.labels.names.at(entry.pilot),row.nameX,27,colour,0);
        text(image,0,entry.totalTime<0?"--:--.---":frontendResultsTime(entry.totalTime),row.timeX,26,colour,2);
        if(row.local>=0)text(image,4,profile,row.profileX,35,colour,0);
        panel.rows.push_back(std::move(image));
    }
    return panel;
}
std::vector<FrontendStatDraw> frontendStatDraws(const FrontendStatComparison &stats,uint32_t random) {
    const std::array<uint8_t,4> cyan{50,255,255,254},gold{163,190,17,254};
    std::vector<FrontendStatDraw> result;
    auto add=[&](unsigned slot,unsigned sprite,int x,int y,float sx,float sy,std::array<uint8_t,4> colour){result.push_back({slot,sprite,x,y,sx,sy,colour});};
    add(87,1,105,135,1,1,gold);
    const int rowY[]{140,149,159,168,178,187,197};
    for(unsigned i=0;i<7;++i)add(88+i,2,110,rowY[i],1,1,cyan);
    add(95,3,170,204,1,1,cyan);add(96,4,272,140,1,1,cyan);
    if(stats.changed>=0&&stats.changed<7)add(97,5,99,int(135+stats.changed*9.5f),1,1,cyan);
    unsigned slot=130;
    for(unsigned i=0;i<7;++i) {
        const float current=stats.current[i],preview=stats.preview[i];
        if(!std::isfinite(current)||!std::isfinite(preview)||current<.05f||current>1||preview<.05f||preview>1)
            throw std::runtime_error("Invalid stat display value");
        const float shared=std::min(current,preview);
        add(slot++,0,172,rowY[i]+2,shared*12,.625f,cyan);
        if(current!=preview) {
            auto colour=preview>current?gold:std::array<uint8_t,4>{255,100,100,254};
            colour[3]=frontendStatDifferenceAlpha(random);
            add(slot++,0,int(172.f+shared*96),rowY[i]+2,std::abs(preview-current)*12,.625f,colour);
        }
    }
    return result;
}
Texture renderFrontendStats(const FrontendFonts &fonts,const FrontendStatSprites &sprites,const std::array<float,7> &bars) {
    FrontendStatComparison comparison;comparison.base=comparison.current=comparison.preview=bars;
    return renderFrontendStats(fonts,sprites,comparison);
}
Texture renderFrontendUpgradeGrid(const FrontendUpgradeSprites &sprites,unsigned selected,const std::array<uint8_t,7> &health,float phase) {
    Texture image;image.width=1280;image.height=960;image.rgba.assign(size_t(image.width)*image.height*4,0);image.clampS=image.clampT=true;
    // Preserve original 320x240 coordinates; the caller supplies a stationary VR surface.
    for(const auto &d:frontendUpgradeGridDraws(selected,health,phase)) {
        const auto &source=sprites.at(d.sprite);
        blitFrontendSprite(image,source,float(d.x*4),float(d.y*4),source.width*d.sx*4,source.height*d.sy*4,d.colour);
    }
    return image;
}
Texture renderFrontendUpgradePanel(const FrontendFonts &fonts,const FrontendUpgradeSprites &sprites,const FrontendStatSprites &stats,
    const PodStats &base,const CareerProfile &profile,unsigned selected,const std::string &partName,const std::string &status) {
    auto image=renderFrontendUpgradeGrid(sprites,selected,profile.health,.4f);
    const auto comparison=frontendUpgradeComparison(base,profile,selected<7?int(selected):-1,
        selected<7?profile.levels[selected]:0,selected<7?profile.health[selected]:255);
    const auto meters=renderFrontendStats(fonts,stats,comparison);
    // Retail 0x455930 calls the statistics submenu at (20,135), whereas
    // the selector card is cropped from (105,135). Undo that crop and
    // the 85-pixel horizontal difference, preserving four texels per pixel.
    blitFrontendSprite(image,meters,-40,216,1024,1024,{255,255,255,255});
    auto label=[&](const std::string &text,float x,float y,float width,float scale,unsigned font=0) {
        const auto &f=fonts[font];draw(image,f,text,x,y,std::min(scale,width/std::max(1,f.width(text))),{50,255,255});
    };
    static const char *categories[]={"TRACTION","TURNING","ACCELERATION","TOP SPEED","AIR BRAKE","COOLING","REPAIR","PIT DROIDS"};
    label("VEHICLE UPGRADES",48,32,720,1.8f,6);
    label(categories[selected],48,132,720,4);
    label(partName,48,190,720,3.3f);
    label("TRUGUTS "+std::to_string(profile.money),48,280,700,3.5f);
    label(status,48,330,720,3);
    label("WATTO'S SHOP",48,862,580,4);label("BACK",780,862,400,4);
    return image;
}
Texture renderFrontendStats(const FrontendFonts &fonts,const FrontendStatSprites &sprites,const FrontendStatComparison &comparison,FrontendStatLayer layer) {
    Texture image;image.width=image.height=1024;image.rgba.assign(1024*1024*4,0);image.clampS=image.clampT=true;
    const std::array<uint8_t,3> cyan{50,255,255};
    // Preserve the original 0x4550d0 panel coordinates within a separate VR surface.
    // Design origin was (105,135); four pixels per original pixel keeps all artwork sharp.
    auto xpos=[](float x){return 120+(x-105)*4;};auto ypos=[](float y){return 324+(y-135)*4;};
    auto sprite=[&](unsigned index,float x,float y,float sx,float sy,const std::array<uint8_t,4> &colour) {
        const auto &source=sprites.at(index);const float left=xpos(x),top=ypos(y),w=source.width*sx*4,h=source.height*sy*4;
        blitFrontendSprite(image,source,left,top,w,h,colour);
    };
    auto label=[&](const std::string &text,float x,float y) {
        // Remove draw()'s top-alignment adjustment to use the original glyph origin.
        int ascent=0;for(const auto &g:fonts[4].glyphs)ascent=std::max(ascent,g.offsetY);
        draw(image,fonts[4],text,xpos(x),ypos(y-ascent),4,cyan);
    };
    const char *labels[]{"Traction","Turning","Accel.","Top Speed","Air Brake","Cooling","Repair"};
    const int rowY[]{140,149,159,168,178,187,197};
    for(auto d:frontendStatDraws(comparison)) {
        const bool difference=d.sprite==0&&d.colour[0]!=50;
        if((layer==FrontendStatLayer::Static&&difference)||(layer==FrontendStatLayer::Difference&&!difference))continue;
        if(layer==FrontendStatLayer::Difference)d.colour[3]=255;
        sprite(d.sprite,float(d.x),float(d.y),d.sx,d.sy,d.colour);
    }
    if(layer==FrontendStatLayer::Difference)return image;
    // Retail queues text separately and draws it after the sprite layer.
    label("Vehicle Statistics",110,131);
    for(unsigned i=0;i<7;++i)label(labels[i],110,float(rowY[i]+2));
    return image;
}
std::vector<FrontendStatDraw> frontendDealDraws(unsigned offered,unsigned fitted,float offset) {
    if(offered>255||fitted>255||!std::isfinite(offset)||std::abs(offset)>10000)throw std::runtime_error("Invalid deal condition");
    const std::array<uint8_t,4> cyan{50,255,255,254},gold{163,190,17,254};
    const int a=int(offset-3),b=int(offset-5);std::vector<FrontendStatDraw> result;
    auto add=[&](unsigned slot,unsigned sprite,int x,int y,float sx,float sy,std::array<uint8_t,4> colour){result.push_back({slot,sprite,x,y,sx,sy,colour});};
    add(123,6,30,a,1,1,gold);add(120,3,34,a+4,1,1,cyan);add(128,11,33,a+19,1,1,cyan);
    add(121,4,42,a+16,1,1,cyan);add(122,5,41,a+27,1,1,cyan);
    add(127,10,174,b,1,1,gold);add(125,8,179,b+5,1,1,cyan);add(129,11,178,b+20,1,1,cyan);
    add(124,7,190,b+23,1,1,cyan);add(126,9,214,b+40,1,1,cyan);
    for(unsigned i=0;i<2;++i){add(118+i,2,194,b+int(i)*11+93,1,1,cyan);add(116+i,1,219,b+int(i)*13+124,1,1,cyan);}
    auto gauge=[&](unsigned slot,int x,int y,float width,float height,unsigned health) {
        const float value=health*.003921568393707275f,empty=1.f-value;
        const float sx=(width-2.f)*.125f,sy=height*.125f;
        add(slot,0,x+3,y+1,sx,sy*empty,{0,0,0,254});
        add(slot+1,0,x+3,int(double(y+1)+double(height)*empty),sx,sy*value,{uint8_t(int(double(empty)*255)),uint8_t(int(double(value)*255)),0,254});
    };
    gauge(144,136,a+17,10,41,offered);gauge(146,255,b+48,7,26,fitted);
    return result;
}
std::vector<FrontendStatDraw> frontendDroidDealDraws(float offset) {
    if(!std::isfinite(offset)||std::abs(offset)>10000)throw std::runtime_error("Invalid droid panel offset");
    const int y=int(offset-5);const std::array<uint8_t,4> cyan{50,255,255,254},gold{163,190,17,254};
    return {{127,10,174,y,1,1,gold},{129,11,178,y+20,1,1,cyan},{124,7,190,y+23,1,1,cyan},
        {118,2,194,y+104,1,1,cyan},{116,1,219,y+124,1,1,cyan},{117,1,219,y+137,1,1,cyan}};
}
Texture renderFrontendDroidDeal(const FrontendFonts &fonts,const FrontendDealSprites &sprites,int money) {
    if(money<0)throw std::runtime_error("Invalid droid wallet");
    Texture image;image.width=image.height=1024;image.clampS=image.clampT=true;image.rgba.assign(1024*1024*4,0);
    constexpr float scale=3.2f;auto x=[](float v){return 40+(v-30)*scale;};auto y=[](float v){return 170+(v+5)*scale;};
    for(const auto &d:frontendDroidDealDraws()) {
        const auto &sprite=sprites[d.sprite];blitFrontendSprite(image,sprite,x(float(d.x)),y(float(d.y)),sprite.width*d.sx*scale,sprite.height*d.sy*scale,d.colour);
    }
    const std::array<uint8_t,3> cyan{50,255,255},gold{163,190,17};
    auto label=[&](const std::string &text,unsigned slot,float px,float py,int align,std::array<uint8_t,3> colour) {
        const auto &font=fonts[slot];const float left=x(px)-font.width(text)*scale*(align==1?.5f:align==2?1.f:0.f);
        int ascent=0;for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        draw(image,font,text,left,y(py)-ascent*scale,scale,colour);
    };
    label("Buy Pit Droid?",4,193,21,0,cyan);
    label("Buy more pit droids to",4,99,25,1,cyan);
    label("make faster repairs to",4,99,33,1,cyan);
    label("your damaged upgrade parts.",4,99,41,1,cyan);
    label("Cost",4,196,102,0,cyan);label("1000",4,276,102,2,cyan);
    label("Truguts",0,254,160,1,gold);label("X "+std::to_string(money),0,290,175,2,money<1000?std::array<uint8_t,3>{255,0,0}:cyan);
    return image;
}
Texture renderFrontendDeal(const FrontendFonts &fonts,const FrontendDealSprites &sprites,const FrontendDeal &deal) {
    if(deal.price<0||deal.trade<0||deal.money<0)throw std::runtime_error("Invalid deal prices");
    Texture image;image.width=image.height=1024;image.clampS=image.clampT=true;image.rgba.assign(1024*1024*4,0);
    constexpr float scale=3.2f;auto x=[](float v){return 40+(v-30)*scale;};auto y=[](float v){return 170+(v+5)*scale;};
    for(const auto &d:frontendDealDraws(deal.offeredHealth,deal.fittedHealth)) {
        const auto &sprite=sprites[d.sprite];blitFrontendSprite(image,sprite,x(float(d.x)),y(float(d.y)),sprite.width*d.sx*scale,sprite.height*d.sy*scale,d.colour);
    }
    const std::array<uint8_t,3> cyan{50,255,255},gold{163,190,17};
    auto label=[&](std::string text,unsigned slot,float px,float py,int align,std::array<uint8_t,3> colour,float maxWidth=1000) {
        const auto &font=fonts[slot];float size=std::min(scale,maxWidth*scale/std::max(1,font.width(text)));
        float left=x(px)-font.width(text)*size*(align==1?.5f:align==2?1.f:0.f);
        int ascent=0;for(const auto &g:font.glyphs)ascent=std::max(ascent,g.offsetY);
        draw(image,font,text,left,y(py)-ascent*size,size,colour);
    };
    label(deal.offeredName,4,86,3,1,cyan,102);label("Price",0,44,15,0,cyan);label(std::to_string(deal.price),0,135,15,2,cyan);
    label("Replace",0,182,1,0,cyan);label(deal.fittedName,4,238,21,1,cyan,102);
    label("Trade",4,196,91,0,cyan);label("Cost",4,196,102,0,cyan);
    label(std::to_string(deal.trade),4,276,91,2,cyan);label(std::to_string(deal.price-deal.trade),4,276,102,2,cyan);
    label("Truguts",0,254,160,1,gold);label("X "+std::to_string(deal.money),0,290,175,2,deal.money<deal.price-deal.trade?std::array<uint8_t,3>{255,0,0}:cyan);
    return image;
}
}
