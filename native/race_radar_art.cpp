// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_radar_art.hpp"
#pragma clang fp contract(off)
namespace rq {
RadarBackground originalRadarBackground(float alpha) {
    if(!std::isfinite(alpha)||alpha<0||alpha>1)throw std::invalid_argument("Invalid radar fade");
    return {alpha>0,232,60,15.625f,3.90625f,{0,55,71,uint8_t(int(static_cast<long double>(alpha)*254.f))}};
}
Texture emptyRadarTexture(){Texture out;out.width=320;out.height=336;out.clampS=out.clampT=true;out.rgba.assign(size_t(out.width)*out.height*4,0);return out;}
Mesh radarCockpitMesh(Vec3 eye,float lift) {
    // Float above the left cowling; a lower panel hides its local marker behind the body.
    const Vec3 center=eye+Vec3{-.85f,1.4f,lift+.25f};Mesh mesh;
    for(const auto &v:std::array<Vertex,4>{Vertex{gameToVR(center+Vec3{-.36f,0,-.378f}),0,1},
        Vertex{gameToVR(center+Vec3{.36f,0,-.378f}),1,1},Vertex{gameToVR(center+Vec3{.36f,0,.378f}),1,0},
        Vertex{gameToVR(center+Vec3{-.36f,0,.378f}),0,0}})mesh.vertices.push_back(v);
    mesh.indices={0,1,2,0,2,3};mesh.translucent=true;return mesh;
}
RadarArtwork loadOriginalRadarArtwork(const std::string &exe,const std::string &sprites) {
    auto fonts=readFrontendFonts(exe);RadarArtwork art;art.font=std::move(fonts[0]);
    art.background=decodeFrontendIntensitySprite(Bytes::read(sprites).asset(75,1,0));return art;
}
std::vector<RadarGlyph> originalRadarGlyphs(const RadarArtwork &art,const std::vector<RadarDot> &dots,
                                         float alpha,bool paused,OriginalRandom &random) {
    if(!std::isfinite(alpha)||alpha<0||alpha>1||dots.size()>190)throw std::invalid_argument("Invalid radar glyph input");
    float first=.78f,second=.83f;
    if(!paused){
        first=float(static_cast<long double>(random.next())*4.656612873077393e-10f*.5f+.5f);
        second=float(static_cast<long double>(random.next())*4.656612873077393e-10f*.5f+.5f);
    }
    auto opacity=[&](float factor){return uint8_t(int(static_cast<long double>(alpha)*factor*255.f));};
    std::array<uint8_t,4> colour{0,255,0,opacity(first)};
    int type=0;unsigned char code='.';std::vector<RadarGlyph> result;result.reserve(dots.size());
    for(const auto &dot:dots) {
        if(dot.type<0||dot.type>4)throw std::invalid_argument("Invalid radar dot type");
        if(dot.type!=type) {
            type=dot.type;
            if(type==1)colour={0,255,255,opacity(1)};
            else if(type==2)colour={255,255,0,opacity(second)};
            else {code='X';colour=type==3?std::array<uint8_t,4>{0,0,255,opacity(1)}:std::array<uint8_t,4>{100,255,100,opacity(second)};}
        }
        const auto *g=art.font.glyph(code);
        if(!g||g->page<0||g->u<0)throw std::runtime_error("Missing original radar glyph");
        result.push_back({dot.x-g->width/2,dot.y+g->height/2,g->offsetX,g->offsetY,g->width,g->height,
                          g->u,g->v,g->flags,g->page,colour});
    }
    return result;
}
Texture renderOriginalRadar(const RadarArtwork &art,const std::vector<RadarGlyph> &glyphs,float alpha) {
    if(!std::isfinite(alpha)||alpha<0||alpha>1)throw std::invalid_argument("Invalid radar fade");
    Texture out=emptyRadarTexture();
    auto blend=[&](int x,int y,std::array<uint8_t,4> colour,unsigned coverage){
        if(x<0||y<0||x>=out.width||y>=out.height)return;
        auto *p=&out.rgba[(size_t(y)*out.width+x)*4];const unsigned a=coverage*colour[3]/255,combined=a*255+p[3]*(255-a);
        if(combined)for(unsigned i=0;i<3;++i)p[i]=uint8_t((colour[i]*a*255+p[i]*p[3]*(255-a))/combined);
        p[3]=uint8_t((combined+127)/255);
    };
    const auto &back=art.background;const auto tint=originalRadarBackground(alpha).colour;
    // Slot25: source75(4x16),position232,60,scale15.625/3.90625.
    for(int y=72;y<322;++y)for(int x=32;x<282;++x) {
        const int u=std::min(back.width-1,int((x+.5f-32)/250*back.width));
        const int v=std::min(back.height-1,int((y+.5f-72)/250*back.height));
        const auto *p=&back.rgba.at(size_t(v*back.width+u)*4);auto colour=tint;
        for(unsigned i=0;i<3;++i)colour[i]=p[i]*tint[i]/255;
        blend(x,y,colour,p[3]);
    }
    for(const auto &q:glyphs) {
        const auto &page=art.font.pages.at(unsigned(q.page));
        for(int y=0;y<q.height;++y)for(int x=0;x<q.width;++x) {
            const unsigned coverage=page.rgba.at(size_t((q.v+y)*page.width+q.u+x)*4+3);
            for(int dy=0;dy<4;++dy)for(int dx=0;dx<4;++dx)
                blend((q.x-q.offsetX-224+x)*4+dx,(q.y-q.offsetY-42+y)*4+dy,q.colour,coverage);
        }
    }
    return out;
}
} // namespace rq
