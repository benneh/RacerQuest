// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_taunt.hpp"
namespace rq {
std::vector<FrontendTauntGlyph> frontendTauntGlyphs(const FrontendFonts &fonts,const std::string &raw,bool rival) {
    unsigned slot=0;int x=160,y=200;bool outline=false;std::vector<FrontendTauntGlyph> result;
    const std::array<uint8_t,4> foreground=rival?std::array<uint8_t,4>{120,170,170,255}:std::array<uint8_t,4>{170,170,0,255};
    const int offsets[9][2]={{-1,-1},{1,1},{1,-1},{-1,1},{-1,0},{1,0},{0,-1},{0,1},{0,0}};
    for(size_t at=0;at<raw.size();) {
        const unsigned char ch=raw[at++];
        if(ch=='~') {
            if(at==raw.size())throw std::runtime_error("Truncated taunt text control");const char op=raw[at++];
            if(op=='f') {if(at==raw.size()||raw[at]<'0'||raw[at]>'6')throw std::runtime_error("Invalid taunt font");slot=unsigned(raw[at++]-'0');}
            else if(op=='o')outline=!outline;
            else if(op=='c')x=160-fonts.at(slot).width(raw.substr(at))/2;
            else if(op=='n') {x=160;const auto height=fonts.at(slot).lineHeight;if(!height||height>256)throw std::runtime_error("Invalid taunt line height");y+=int(height);}
            else throw std::runtime_error("Unsupported taunt text control");
            continue;
        }
        const auto *g=fonts.at(slot).glyph(ch);if(!g)continue;
        if(g->page>=0&&g->u>=0)for(unsigned i=outline?0:8;i<9;++i) {
            result.push_back({slot,x+offsets[i][0],y+offsets[i][1],g->offsetX,g->offsetY,g->page,g->u,g->v,g->width,g->height,g->flags,i==8?foreground:std::array<uint8_t,4>{0,0,0,255}});
        }
        x+=g->advance;
    }
    if(result.empty()||result.size()>4096)throw std::runtime_error("Invalid taunt glyph count");return result;
}
FrontendTauntCaption renderFrontendTauntCaption(const FrontendFonts &fonts,const std::vector<FrontendTauntGlyph> &glyphs) {
    if(glyphs.empty())throw std::runtime_error("Empty taunt caption");int left=10000,top=10000,right=-10000,bottom=-10000;
    for(const auto &q:glyphs){left=std::min(left,q.x-q.offsetX);top=std::min(top,q.y-q.offsetY);right=std::max(right,q.x-q.offsetX+q.width);bottom=std::max(bottom,q.y-q.offsetY+q.height);}
    FrontendTauntCaption result;result.x=left;result.y=top;auto &image=result.texture;image.width=(right-left)*4;image.height=(bottom-top)*4;
    if(image.width<1||image.height<1||image.width>8192||image.height>2048)throw std::runtime_error("Oversized taunt caption");
    image.rgba.assign(size_t(image.width)*image.height*4,0);image.clampS=image.clampT=true;
    for(const auto &q:glyphs) {
        const auto &page=fonts.at(q.font).pages.at(q.page);
        for(int y=0;y<q.height;++y)for(int x=0;x<q.width;++x) {
            const unsigned alpha=page.rgba.at(size_t((q.v+y)*page.width+q.u+x)*4+3)*q.colour[3]/255;
            for(unsigned dy=0;dy<4;++dy)for(unsigned dx=0;dx<4;++dx) {
                auto *d=&image.rgba[size_t(((q.y-q.offsetY-top+y)*4+int(dy))*image.width+(q.x-q.offsetX-left+x)*4+int(dx))*4];
                const unsigned combined=alpha*255+d[3]*(255-alpha);
                if(combined)for(unsigned c=0;c<3;++c)d[c]=uint8_t((q.colour[c]*alpha*255+d[c]*d[3]*(255-alpha))/combined);
                d[3]=uint8_t((combined+127)/255);
            }
        }
    }
    return result;
}
}
