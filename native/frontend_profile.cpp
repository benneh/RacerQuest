// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_profile.hpp"
#include "physics.hpp"
namespace rq {
const Texture &FrontendMenuTheme::image(unsigned id) const {
    const auto found=std::find_if(images.begin(),images.end(),[&](const auto &entry){return entry.id==id;});
    if(found==images.end())throw std::runtime_error("Missing original widget image");return found->texture;
}
FrontendMenuTheme loadFrontendMenuTheme(const std::string &directory) {
    FrontendMenuTheme theme;
    const std::pair<unsigned,const char *> names[]{
        {1009,"background"},{1016,"ok_button"},{1017,"ok_button_selected"},
        {2000,"window_end"},{2001,"window_strchbars"},{2002,"window_end_selected"},{2003,"window_strchbars_selected"},
        {2008,"settings_btn_end"},{2009,"settings_btn_strch_end"},{2010,"settings_btn_end2"},
        {2011,"settings_btn_end_selected"},{2012,"settings_btn_strch_selected"},{2013,"settings_btn_end2_selected"},{2014,"settings_btnback_end"},
        {3000,"edit_window_corner"},{3001,"edit_window_vert"},{3002,"edit_window_hor"},
        {3003,"edit_window_bar_end"},{3004,"edit_window_bar_strch"},{3005,"edit_window_bar_end_selected"},{3006,"edit_window_bar_strch_selected"},
        {3100,"sml_edit_box_corner"},{3101,"sml_edit_box_left"},{3102,"sml_edit_box_bottom"},
        {5000,"sliderbar_end"},{5001,"sliderbar_strch"},{5006,"slider_plus"},{5007,"slider_minus"},
        {5010,"vsliderbar_end"},{5011,"vsliderbar_strch"},{5012,"vsliderbar_end_selected"},{5013,"vsliderbar_strch_selected"}};
    for(const auto &[id,name]:names)theme.images.push_back({id,decodeFrontendTga(Bytes::read(directory+"/"+name+".tga"))});return theme;
}
namespace {
void validateRect(const std::array<int,4> &rect) {
    if(rect[0]<-4096||rect[1]<-4096||rect[2]>8192||rect[3]>8192||rect[2]<rect[0]||rect[3]<rect[1])throw std::runtime_error("Invalid original widget rectangle");
}
}
std::vector<FrontendWidgetSprite> frontendPanelFrame(const FrontendMenuTheme &theme,std::array<int,4> r,bool entry,bool selected,unsigned screenWidth) {
    validateRect(r);if(!screenWidth||screenWidth>16384)throw std::runtime_error("Invalid widget screen width");
    const unsigned base=entry?3100:3000;const auto &corner=theme.image(base),&vert=theme.image(base+1),&hor=theme.image(base+2);
    const int cw=corner.width,ch=corner.height;const auto [l,t,right,bottom]=r;
    const int hw=right-l+1-cw*2+(screenWidth==640?0:hor.width*2);
    const int vh=bottom-t+1-ch*2+(screenWidth==640?0:vert.height*2);
    std::vector<FrontendWidgetSprite> out;
    auto add=[&](unsigned slot,unsigned image,std::array<int,4> rect,unsigned flags=0){out.push_back({slot,image,rect,1,flags});};
    add(0,1009,entry?std::array<int,4>{l+cw,t+4,right-cw,bottom-3}:std::array<int,4>{l+10,t+10,right-10,bottom-10});out.back().colour={0,0,0,150};
    add(1,base,{l,t,l+cw-1,t+ch-1},0x200000);
    add(2,base+2,{l+cw,t,l+cw+hw-1,t+hor.height-1},0x200000);
    add(3,base,{right-cw+1,t,right,t+ch-1},0x600000);
    add(4,base+1,{l,t+ch,l+vert.width-1,t+ch+vh-1});
    add(5,base+1,{right-cw+1,t+ch,right-cw+vert.width,t+ch+vh-1},0x400000);
    add(6,base,{l,bottom-ch+1,l+cw-1,bottom});
    add(7,base+2,{l+cw,bottom-hor.height+1,l+cw+hw-1,bottom});
    add(8,base,{right-cw+1,bottom-hor.height+1,right,bottom-hor.height+ch},0x400000);
    if(!entry) {
        const unsigned end=selected?3005:3003,stretch=end+1;const auto &a=theme.image(end),&b=theme.image(stretch);
        add(9,end,{l+cw,t,l+cw+a.width-1,t+a.height-1});
        add(10,stretch,{l+cw+a.width,t,right-cw-a.width,t+b.height-1});
        add(11,end,{right-cw-a.width+1,t,right-cw,t+b.height-1},0x400000);
        add(12,end,{l+cw,bottom-b.height+1,l+cw+a.width-1,bottom-b.height+a.height});
        add(13,stretch,{l+cw+a.width,bottom-b.height+1,right-cw-a.width,bottom});
        add(14,end,{right-cw-a.width+1,bottom-b.height+1,right-cw,bottom},0x400000);
    }
    return out;
}
std::vector<FrontendWidgetSprite> frontendButtonFrame(const FrontendMenuTheme &theme,std::array<int,4> r,unsigned flags,bool selected) {
    validateRect(r);std::vector<FrontendWidgetSprite> out;const auto [l,t,right,bottom]=r;
    if(flags==0x200000) {
        const auto &a=theme.image(1016);out.push_back({0,1016,{l,t,l+a.width-1,t+a.height-1}});return out;
    }
    if(flags!=0x100000&&flags!=0x1020000&&flags!=0x10000)throw std::runtime_error("Unsupported original profile button style");
    const bool back=flags==0x1020000,settings=back||flags==0x10000;
    const unsigned a=settings?(selected?2011:back?2014:2008):(selected?2002:2000);
    const unsigned b=settings?(selected?2012:2009):(selected?2003:2001),c=settings?(selected?2013:2010):a;
    const int offset=back?-14:settings?-26:-20;const unsigned flip=back?0x200000:0;
    const auto &left=theme.image(a),&rightImage=theme.image(c);
    out.push_back({0,a,{l,t,l+left.width-1,t+rightImage.height-1},1,flip,{255,255,255,255},0,offset});
    out.push_back({1,b,{l+left.width,t,right-rightImage.width,t+rightImage.height-1},1,flip,{255,255,255,255},0,offset});
    out.push_back({2,c,{right-rightImage.width+1,t,right,t+rightImage.height-1},1,flip|0x400000,{255,255,255,255},0,offset});return out;
}
std::vector<FrontendWidgetSprite> frontendProfileScroll(const FrontendMenuTheme &theme,int x,int y,int length,bool selected) {
    if(length<90||length>8192)throw std::runtime_error("Invalid roster scroll control length");
    const unsigned end=selected?5012:5010,middle=end+1;
    const auto &cap=theme.image(end);const auto &bar=theme.image(middle);
    const std::array<int,4> top{x,y,x+cap.width-1,y+cap.height-1},bottom{x,y+length-cap.height,x+cap.width-1,y+length-1};
    std::vector<FrontendWidgetSprite> out;
    out.push_back({0,1009,{x+15,top[3]+1-7,x+bar.width-16,bottom[1]-1+7},1,0,{0,0,0,130}});
    out.push_back({1,end,top});out.push_back({2,middle,{x,top[3]+1,x+bar.width-1,bottom[1]-1}});
    out.push_back({3,end,bottom,1,0x200000});
    for(unsigned i=0;i<2;++i) {
        const unsigned image=i?5006:5007;const auto &arrow=theme.image(image);const auto &r=i?bottom:top;
        const int left=r[0]+((r[2]-r[0]+1-arrow.width)>>1),t=r[1]+((r[3]-r[1]+1-arrow.height)>>1);
        out.push_back({4+i,image,{left,t,left+arrow.width-1,t+arrow.height-1}});
    }
    return out;
}
unsigned frontendProfileScrollStep(unsigned count,unsigned first,int direction) {
    if(first>count||direction==0)throw std::runtime_error("Invalid roster scroll state");
    return direction<0?(first?first-1:0):(first<count?first+1:count);
}
bool frontendProfileScrollVisible(const FrontendFonts &fonts,const FrontendProfileView &view) {
    if(view.first)return true;
    int y=166;
    for(const auto &entry:view.entries) {
        const auto value=entry.name.empty()?"(unnamed racer "+std::to_string(entry.id)+")":entry.name;
        const int height=std::max(1,frontendWidgetTextHeight(fonts[0],value));
        if(y+height>=313)return true;y+=height+5;
    }
    return false;
}
int frontendWidgetTextHeight(const FrontendFont &font,const std::string &text) {
    int sum=0,count=0;
    for(size_t i=0;i<text.size();++i) {
        unsigned char ch=text[i];if(ch=='~'){if(++i>=text.size()||text[i]=='n')break;if(text[i]!='~')continue;}
        if(const auto *g=font.glyph(ch)){sum+=g->height;++count;}
    }
    return count?sum/count:0;
}
std::vector<FrontendProfileWidget> frontendProfileLayout(const FrontendFonts &fonts,const FrontendMenuTheme &theme,const FrontendProfileLabels &labels) {
    const auto &font=fonts[0];const int height=frontendWidgetTextHeight(font,labels.remove),width=font.width(labels.remove);const auto &ok=theme.image(1016);
    if(!height)throw std::runtime_error("Missing original profile label metrics");
    using K=FrontendProfileWidget::Kind;
    return {{K::List,0x2732,0,{195,140,444,339},0,{}},
        {K::Entry,0x2731,0,{195,359,444,358+height*6},0x20000,{}},
        {K::Label,0x273a,6,{195,364,195,364},0,labels.current},
        {K::Button,0x2737,0,{45,180,44+width+width/2,179+height*3},0x100000,labels.create},
        {K::Button,0x2738,0,{45,210,44+width+width/2,209+height*3},0x100000,labels.remove},
        {K::Button,0x2748,6,{0,420,179,444},0x1020000,labels.back},
        {K::Button,2,6,{520,380,518+ok.width,378+ok.height},0x200000,labels.ok}};
}
FrontendProfileNameGeometry frontendProfileNameGeometry(const FrontendFonts &fonts,const std::string &draft,std::array<int,4> rect) {
    validateRect(rect);if(draft.size()>32)throw std::runtime_error("Oversized profile name field");
    const auto &font=fonts[0];const int x=rect[0]+font.width(" ")*5,height=rect[3]-rect[1]+1;
    const int glyphHeight=frontendWidgetTextHeight(font,"l");
    // DrawTextAligned0x120000: vertical center and five-space indentation.
    // The caret follows the actual rendered advances, including folded-case
    // glyphs, rather than raw-font substring lookup outside its glyph range.
    return {x,rect[1]+(height-frontendWidgetTextHeight(font,draft))/2,
        {x+font.width(draft),rect[1]+height/2-glyphHeight,1,glyphHeight*2}};
}
Texture renderFrontendWidgetArtwork(const FrontendMenuTheme &theme,const std::vector<FrontendWidgetSprite> &draws,unsigned scale) {
    if(!scale||scale>4)throw std::runtime_error("Invalid widget artwork scale");Texture out;out.width=int(640*scale);out.height=int(480*scale);
    out.clampS=out.clampT=true;out.rgba.assign(size_t(out.width)*out.height*4,0);
    for(const auto &d:draws) {
        const auto &source=theme.image(d.image);const auto [left,top,right,bottom]=d.rect;const int w=right-left+1,h=bottom-top+1;if(w<=0||h<=0)continue;
        for(int y=std::max(0,(top+d.dy)*int(scale));y<std::min(out.height,(bottom+d.dy+1)*int(scale));++y)
            for(int x=std::max(0,(left+d.dx)*int(scale));x<std::min(out.width,(right+d.dx+1)*int(scale));++x) {
                int u=int(((x+.5)/scale-left-d.dx)*source.width/w),v=int(((y+.5)/scale-top-d.dy)*source.height/h);
                if(d.flags&0x400000)u=source.width-1-u;if(d.flags&0x200000)v=source.height-1-v;
                const auto *p=&source.rgba[(v*source.width+u)*4];auto *q=&out.rgba[(size_t(y)*out.width+x)*4];
                const unsigned a=p[3]*d.colour[3]/255,total=a*255+q[3]*(255-a);
                if(total)for(unsigned c=0;c<3;++c)q[c]=uint8_t(((p[c]*d.colour[c]/255)*a*255+q[c]*q[3]*(255-a))/total);q[3]=uint8_t((total+127)/255);
            }
    }return out;
}
FrontendProfileAssets loadFrontendProfileAssets(const std::string &directory,const std::string &executable) {
    return {loadFrontendMenuTheme(directory),loadFrontendTitleArtwork(directory),readFrontendFonts(executable),readFrontendProfileLabels(executable)};
}
}
