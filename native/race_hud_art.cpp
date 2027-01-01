// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_hud_art.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
namespace rq {
namespace {
constexpr int zoom=4,margin=8;
struct Piece {Texture image;bool extend=false;RaceHudArtwork::Image *target=nullptr;};
// Give clear texels the colour of their neighbours, so filtering has no dark rim.
void spreadColour(Texture &image) {
    const auto source=image.rgba;
    for(int y=0;y<image.height;++y)for(int x=0;x<image.width;++x) {
        auto *p=&image.rgba[size_t(y*image.width+x)*4];if(p[3])continue;
        unsigned total[3]{},count=0;
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx) {
            const int sx=x+dx,sy=y+dy;if(sx<0||sy<0||sx>=image.width||sy>=image.height)continue;
            const auto *s=&source[size_t(sy*image.width+sx)*4];if(!s[3])continue;
            for(unsigned c=0;c<3;++c)total[c]+=s[c];++count;
        }
        if(count)for(unsigned c=0;c<3;++c)p[c]=uint8_t(total[c]/count);
    }
}
std::array<float,4> cubic(float t) {
    const float t2=t*t,t3=t2*t;
    return {(-t3+2*t2-t)*.5f,(3*t3-5*t2+2)*.5f,(-3*t3+4*t2+t)*.5f,(t3-t2)*.5f};
}
// Smooth enlargement. Outside the image, sprites repeat their edge and glyphs are clear.
void paste(Texture &atlas,int left,int top,const Piece &piece) {
    const auto &s=piece.image;
    for(int y=-margin;y<s.height*zoom+margin;++y)for(int x=-margin;x<s.width*zoom+margin;++x) {
        float sx=(x+.5f)/zoom,sy=(y+.5f)/zoom;
        if(piece.extend){sx=std::clamp(sx,.5f/zoom,s.width-.5f/zoom);sy=std::clamp(sy,.5f/zoom,s.height-.5f/zoom);}
        sx-=.5f;sy-=.5f;
        const int bx=int(std::floor(sx)),by=int(std::floor(sy));const auto wx=cubic(sx-bx),wy=cubic(sy-by);
        float sum[4]{};
        for(int j=0;j<4;++j)for(int i=0;i<4;++i) {
            const int px=bx+i-1,py=by+j-1;const bool inside=px>=0&&py>=0&&px<s.width&&py<s.height;
            const auto *p=&s.rgba[size_t(std::clamp(py,0,s.height-1)*s.width+std::clamp(px,0,s.width-1))*4];
            for(unsigned c=0;c<4;++c)sum[c]+=wx[i]*wy[j]*(c==3&&!inside&&!piece.extend?0:p[c]);
        }
        auto *d=&atlas.rgba[(size_t(top+y)*atlas.width+left+x)*4];
        for(unsigned c=0;c<4;++c)d[c]=uint8_t(std::clamp(sum[c]+.5f,0.f,255.f));
    }
}
struct Builder {
    const RaceHudArtwork &art;std::vector<Vertex> &out;unsigned quads=0;bool bar=false;float aside=0;
    void place(bool top,float x){bar=top;aside=top?0:x<160?-raceHudSideDegrees:raceHudSideDegrees;}
    Vertex vertex(float x,float y,float u,float v,const std::array<uint8_t,4> &c) const {
        Vertex r{raceHudPoint(x,y,bar,aside),u,v};std::copy(c.begin(),c.end(),r.color);return r;
    }
    bool room() const {return quads<raceHudQuads;}
    void quad(const Vertex &a,const Vertex &b,const Vertex &c,const Vertex &d) {
        if(!room())return;out.push_back(a);out.push_back(b);out.push_back(c);out.push_back(d);++quads;
    }
    void image(const RaceHudArtwork::Image &i,float x,float y,float sx,float sy,bool flip,const std::array<uint8_t,4> &c,bool fadeEnds=false) {
        const float w=i.width*sx,h=i.height*sy;if(w<=0||h<=0||!c[3])return;
        const float u0=flip?i.u1:i.u0,u1=flip?i.u0:i.u1;const int steps=std::max(1,int(std::ceil(w/24)));
        for(int n=0;n<steps;++n) {
            const float a=float(n)/steps,b=float(n+1)/steps,ua=u0+(u1-u0)*a,ub=u0+(u1-u0)*b;
            auto ca=c,cb=c;if(fadeEnds){if(!n)ca[3]=0;if(n+1==steps)cb[3]=0;}
            quad(vertex(x+w*a,y+h,ua,i.v1,ca),vertex(x+w*b,y+h,ub,i.v1,cb),vertex(x+w*b,y,ub,i.v0,cb),vertex(x+w*a,y,ua,i.v0,ca));
        }
    }
    // The gauge sweeps around the image from bottom left, by the right edge, to top left.
    void gauge(const RaceHudArtwork::Image &i,const RaceHudSprite &s,float value) {
        value=std::clamp(value,0.f,1.f);if(!(value>0))return;
        auto at=[](float t)->std::array<float,2>{return t<.25f?std::array<float,2>{t*4,1}:t<.75f?std::array<float,2>{1,1-(t-.25f)*2}:std::array<float,2>{1-(t-.75f)*4,0};};
        auto point=[&](std::array<float,2> p){return vertex(s.x+p[0]*i.width,s.y+p[1]*i.height,i.u0+(i.u1-i.u0)*p[0],i.v0+(i.v1-i.v0)*p[1],s.colour);};
        const auto centre=point({0,.5f});float from=0;
        for(float stop:{.25f,.75f,1.f}) {
            const float to=std::min(stop,value);if(to<=from)break;
            quad(centre,point(at(from)),point(at(to)),centre);from=to;
        }
    }
    void text(const RaceHudText &t) {
        const std::string value=t.timed?t.text+frontendFinishTime(std::clamp(t.seconds,0.f,59999.f)):t.text;
        unsigned slot=0;bool shadow=false;int pen=t.x,line=t.y;
        for(size_t at=0;at<value.size();++at) {
            if(value[at]=='~') {
                if(++at>=value.size())break;
                switch(value[at]) {
                case 'f':if(++at<value.size()&&value[at]>='0'&&value[at]<='6')slot=unsigned(value[at]-'0');break;
                case 's':shadow=!shadow;break;
                case 'c':pen=t.x-art.fonts[slot].width(value.substr(at+1))/2;break;
                case 'r':pen=t.x-art.fonts[slot].width(value.substr(at+1));break;
                case 'n':pen=t.x;line+=int(art.fonts[slot].lineHeight);break;
                default:break; // "~~" draws nothing.
                }
                continue;
            }
            const auto code=static_cast<unsigned char>(value[at]);const auto *g=art.fonts[slot].glyph(code);if(!g)continue;
            const auto found=art.glyphs.find({slot,code});
            if(found!=art.glyphs.end()) {
                const float x=float(pen-g->offsetX),y=float(line-g->offsetY);
                if(shadow)image(found->second,x+1,y+1,1,1,false,{0,0,0,t.colour[3]});
                image(found->second,x,y,1,1,false,t.colour);
            }
            pen+=g->advance;
        }
    }
};
} // namespace
Texture decodeRaceHudEngineSprite(const Bytes &asset) {
    asset.check(0,20);Texture out;out.width=asset.u16(0);out.height=asset.u16(2);
    const unsigned pages=asset.u16(12),palette=asset.u32(8),table=asset.u32(16);
    if(out.width<1||out.height<1||out.width>256||out.height>256||!pages||pages>64||asset.u8(4)!=2||asset.u8(5)!=0||table<20)
        throw std::runtime_error("Unsupported race display sprite");
    asset.check(table,pages*8);asset.check(palette,32);
    out.rgba.assign(size_t(out.width)*out.height*4,0);out.clampS=out.clampT=true;
    unsigned x=0,y=0,rowHeight=0;
    for(unsigned page=0;page<pages;++page) {
        const unsigned at=table+page*8,w=asset.u16(at),h=asset.u16(at+2),offset=asset.u32(at+4);
        if(!w||!h||w>unsigned(out.width)||h>unsigned(out.height))throw std::runtime_error("Invalid race display sprite page");
        if(x+w>unsigned(out.width)){x=0;y+=rowHeight;rowHeight=0;}
        if(y+h>unsigned(out.height))throw std::runtime_error("Race display sprite page outside image");
        const unsigned stride=((w+15)&~15u)/2;asset.check(offset,size_t(stride)*h);
        for(unsigned py=0;py<h;++py)for(unsigned px=0;px<w;++px) {
            const auto packed=asset.u8(offset+py*stride+px/2);
            const auto c=asset.u16(palette+((px&1)?packed&15:packed>>4)*2);
            auto *d=&out.rgba[((y+h-1-py)*out.width+x+px)*4];
            d[0]=uint8_t(((c>>11)&31)*255/31);d[1]=uint8_t(((c>>6)&31)*255/31);d[2]=uint8_t(((c>>1)&31)*255/31);d[3]=(c&1)?255:0;
        }
        x+=w;rowHeight=std::max(rowHeight,h);
    }
    return out;
}
RaceHudArtwork loadRaceHudArtwork(const std::string &executable,const std::string &spriteBlock) {
    RaceHudArtwork art;art.labels=readRaceHudLabels(executable);art.fonts=readFrontendFonts(executable);
    const auto block=Bytes::read(spriteBlock);std::vector<Piece> pieces;
    const std::pair<int,unsigned> table[]={{0,100},{1,100},{2,103},{3,102},{4,105},{7,107},{9,108},{10,102},{11,106},{12,106},{13,75},
        {15,99},{16,99},{17,104},{18,101},{27,46},{28,47},{29,48},{30,46},{31,47},{32,48},{33,49},{34,49}};
    for(const auto &[slot,id]:table) {
        const auto asset=block.asset(id,1,0);
        Piece piece{slot>=27?decodeRaceHudEngineSprite(asset):id==99?decodeFrontendPortrait(asset):decodeFrontendIntensitySprite(asset,true),true,&art.slots[slot]};
        spreadColour(piece.image);pieces.push_back(std::move(piece));
    }
    for(unsigned n=0;n<3;++n) { // Original sprite slots 0xa1 to 0xa3.
        Piece piece{decodeFrontendIntensitySprite(block.asset(19+n,1,0),true),false,&art.countdown[n]};
        spreadColour(piece.image);pieces.push_back(std::move(piece));
    }
    std::array<std::set<unsigned char>,7> used;
    auto use=[&](unsigned font,const std::string &text) {
        for(size_t i=0;i<text.size();++i){if(text[i]=='~'){++i;continue;}used[font].insert(static_cast<unsigned char>(text[i]));}
    };
    const auto &l=art.labels;
    for(const auto *text:{&l.lapTime,&l.newRecord,&l.time,&l.lap,&l.position,&l.fire,&l.overheat,&l.temperature,&l.warning,&l.repairing,&l.repair})use(0,*text);
    use(2,"0123456789");use(3,"0123456789:./");use(4,l.boost);use(6,l.finalLap);
    for(unsigned font=0;font<used.size();++font)for(const auto code:used[font]) {
        const auto *g=art.fonts[font].glyph(code);if(!g||g->page<0||g->u<0||g->width<1||g->height<1)continue;
        Piece piece;piece.image.width=g->width;piece.image.height=g->height;piece.image.rgba.resize(size_t(g->width)*g->height*4);
        const auto &page=art.fonts[font].pages.at(unsigned(g->page));
        for(int y=0;y<g->height;++y)std::copy_n(&page.rgba.at(size_t((g->v+y)*page.width+g->u)*4),g->width*4,&piece.image.rgba[size_t(y*g->width)*4]);
        piece.target=&art.glyphs[{font,code}];pieces.push_back(std::move(piece));
    }
    // Simple shelves, tallest first.
    std::stable_sort(pieces.begin(),pieces.end(),[](const auto &a,const auto &b){return a.image.height>b.image.height;});
    std::vector<std::array<int,2>> places;int x=0,y=0,shelf=0;constexpr int width=1024;
    for(const auto &p:pieces) {
        const int w=p.image.width*zoom+margin*2,h=p.image.height*zoom+margin*2;
        if(w>width)throw std::runtime_error("Oversized race display sprite");
        if(x+w>width){x=0;y+=shelf;shelf=0;}
        places.push_back({x+margin,y+margin});x+=w;shelf=std::max(shelf,h);
    }
    int height=256;while(height<y+shelf)height*=2;
    if(height>4096)throw std::runtime_error("Oversized race display artwork");
    auto &atlas=art.atlas;atlas.width=width;atlas.height=height;atlas.clampS=atlas.clampT=true;atlas.rgba.assign(size_t(width)*height*4,0);
    for(size_t i=0;i<pieces.size();++i) {
        const auto &p=pieces[i];const auto [left,top]=places[i];paste(atlas,left,top,p);
        *p.target={float(left)/width,float(top)/height,float(left+p.image.width*zoom)/width,float(top+p.image.height*zoom)/height,p.image.width,p.image.height};
    }
    return art;
}
Vec3 raceHudPoint(float x,float y,bool bar,float asideDegrees) {
    constexpr float unit=raceHudWidthDegrees*3.14159265f/180/320;
    const float angle=(x-160)*unit+asideDegrees*3.14159265f/180;
    if(bar) {
        const float tilt=raceHudBarDegrees*3.14159265f/180,c=std::cos(tilt),s=std::sin(tilt);
        const float up=(raceHudBarCentre-y)*unit,ahead=std::cos(angle);
        return {std::sin(angle)*raceHudDistance,(up*c+ahead*s)*raceHudDistance,(up*s-ahead*c)*raceHudDistance};
    }
    return {std::sin(angle)*raceHudDistance,(120-y)*unit*raceHudDistance,-std::cos(angle)*raceHudDistance};
}
unsigned buildRaceHudVertices(const RaceHudArtwork &art,const RaceHudFrame &frame,const RaceHudState &state,std::vector<Vertex> &out) {
    out.clear();Builder b{art,out};
    auto sprites=frame.sprites;std::sort(sprites.begin(),sprites.end(),[](const auto &a,const auto &b){return a.slot<b.slot;});
    for(const auto &s:sprites) {
        const auto &image=art.slots.at(size_t(s.slot));b.place(s.y<=35,float(s.x));
        if(s.slot==15)b.gauge(image,s,state.dial);
        else if(s.slot==16)b.gauge(image,s,state.heatDial);
        else b.image(image,float(s.x),float(s.y),s.sx,s.sy,s.slot==10||(s.slot>=30&&s.slot<=32),s.colour,
                     s.slot==13); // This band ran off both sides of the original screen.
    }
    for(const auto &t:frame.texts){b.place(t.y<=70,float(t.x));b.text(t);} // Includes the new record message.
    return b.quads;
}
unsigned buildRaceCountdownVertices(const RaceHudArtwork &art,const RaceCountdownSymbol &symbol,std::vector<Vertex> &out) {
    out.clear();if(symbol.number<1||symbol.number>3)return 0;
    Builder b{art,out};const auto &image=art.countdown[size_t(symbol.number-1)];
    // The original draws it centred on 160,100.
    b.image(image,160-image.width*symbol.size*.5f,100-image.height*symbol.size*.5f,symbol.size,symbol.size,false,symbol.colour);
    return b.quads;
}
unsigned buildRaceMessageVertices(const RaceHudArtwork &art,const RaceHudText &message,std::vector<Vertex> &out) {
    out.clear();Builder b{art,out};b.text(message);return b.quads; // At its original place, not on the bar.
}
Mesh raceHudBuffer(unsigned quads) {
    Mesh mesh;mesh.vertices.resize(quads*4);mesh.indices.reserve(quads*6);
    for(unsigned q=0;q<quads;++q)for(unsigned i:{0u,1u,2u,0u,2u,3u})mesh.indices.push_back(q*4+i);
    mesh.translucent=true;return mesh;
}
Mesh raceHudMapMesh() {
    Mesh mesh;mesh.translucent=true;constexpr unsigned columns=8;
    for(unsigned i=0;i<=columns;++i)for(unsigned bottom=0;bottom<2;++bottom) {
        const float u=float(i)/columns;mesh.vertices.push_back({raceHudPoint(224+80*u,bottom?126.f:42.f,false,raceHudSideDegrees),u,float(bottom)});
    }
    for(unsigned i=0;i<columns;++i)for(unsigned n:{1u,3u,2u,1u,2u,0u})mesh.indices.push_back(i*2+n);
    return mesh;
}
} // namespace rq
