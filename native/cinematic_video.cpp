// SPDX-License-Identifier: LGPL-2.1-or-later
// Adapted from FFmpeg n7.1.1 libavcodec/sanm.c:
// Copyright (c) 2006 Cyril Zorin; (c) 2011 Konstantin Shishkov.
// Modified for standalone C++, bounded reads, fixed-size RGB565 output and RAII.
// See notices/ffmpeg/COPYING.LGPLv2.1 in distributed source.
#include "cinematic_video.hpp"
#include "sanm_tables.hpp"
#include <array>
#include <cstring>
#include <stdexcept>
namespace rq {
namespace {
void check(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
struct Reader {
    const std::vector<uint8_t> &data;size_t at=0;
    void need(size_t n)const{check(n<=data.size()-at,"Truncated cinematic video packet");}
    uint8_t byte(){need(1);return data[at++];}
    uint16_t word(){auto a=byte();return a|uint16_t(byte())<<8;}
    uint32_t dword(){auto a=word();return a|uint32_t(word())<<16;}
    void skip(size_t n){need(n);at+=n;}
    void rle(uint8_t *out,size_t count){
        while(count){
            const unsigned opcode=byte(),run=(opcode>>1)+1;
            check(run<=count,"Cinematic RLE exceeds output");
            if(opcode&1)std::memset(out,byte(),run);
            else{need(run);std::memcpy(out,data.data()+at,run);at+=run;}
            out+=run;count-=run;
        }
    }
};
}
struct CinematicVideo::Impl {
    unsigned width,height;
    std::array<std::vector<uint16_t>,3> frames;
    std::vector<uint16_t> output;
    std::vector<uint8_t> rle;
    std::array<uint16_t,256> codebook{};
    std::array<uint16_t,4> small{};
    int8_t glyph4[256][16]{},glyph8[256][64]{};
    bool failed=false;
    Impl(unsigned w,unsigned h):width(w),height(h){
        check(w>0 && h>0 && w<=2048 && h<=2048 && w%8==0 && h%8==0,
              "Unsupported cinematic video dimensions");
        for(auto &f:frames)f.resize(size_t(w)*h);
        output.resize(size_t(w)*h);rle.resize(size_t(w)*h*2);
        sanm::make_glyphs(glyph4[0],sanm::glyph4_x,sanm::glyph4_y,4);
        sanm::make_glyphs(glyph8[0],sanm::glyph8_x,sanm::glyph8_y,8);
    }
    void fill(unsigned x,unsigned y,unsigned size,uint16_t color){
        for(unsigned row=0;row<size;++row)
            std::fill_n(frames[0].begin()+(y+row)*width+x,size,color);
    }
    void copy(unsigned x,unsigned y,unsigned size,unsigned source,int dx=0,int dy=0){
        const int first=int(x)+dx+(int(y)+dy)*int(width);
        const int last=first+int(size-1)*int(width+1);
        // Preserve the original decoder's ignored invalid-vector behavior.
        // Linear row wrapping is legal; checking x alone would reject real data.
        if(first<0 || last>=int(frames[source].size()))return;
        for(unsigned row=0;row<size;++row)
            std::copy_n(frames[source].begin()+first+row*width,size,
                        frames[0].begin()+(y+row)*width+x);
    }
    void glyph(unsigned x,unsigned y,unsigned size,unsigned index,uint16_t fg,uint16_t bg){
        const int8_t *mask=size==8?glyph8[index]:glyph4[index];
        for(unsigned row=0;row<size;++row)for(unsigned col=0;col<size;++col)
            frames[0][(y+row)*width+x+col]=*mask++?bg:fg;
    }
    void pixels(Reader &r,unsigned x,unsigned y,unsigned size,bool indexed){
        if(size==2){
            for(unsigned row=0;row<2;++row)for(unsigned col=0;col<2;++col)
                frames[0][(y+row)*width+x+col]=indexed?codebook[r.byte()]:r.word();
        }else{
            const unsigned index=r.byte();
            const uint16_t bg=indexed?codebook[r.byte()]:r.word();
            const uint16_t fg=indexed?codebook[r.byte()]:r.word();
            glyph(x,y,size,index,fg,bg);
        }
    }
    void block(Reader &r,unsigned x,unsigned y,unsigned size){
        const unsigned opcode=r.byte();
        if(opcode<0xf5){
            copy(x,y,size,2,sanm::motion_vectors[opcode][0],sanm::motion_vectors[opcode][1]);
        }else switch(opcode){
        case 0xf5:{
            const int offset=int16_t(r.word());
            copy(x,y,size,2,offset%int(width),offset/int(width));break;
        }
        case 0xf6:copy(x,y,size,1);break;
        case 0xf7:pixels(r,x,y,size,true);break;
        case 0xf8:pixels(r,x,y,size,false);break;
        case 0xf9:case 0xfa:case 0xfb:case 0xfc:fill(x,y,size,small[opcode-0xf9]);break;
        case 0xfd:fill(x,y,size,codebook[r.byte()]);break;
        case 0xfe:fill(x,y,size,r.word());break;
        case 0xff:
            if(size==2)pixels(r,x,y,size,false);
            else{
                size/=2;
                block(r,x,y,size);block(r,x+size,y,size);
                block(r,x,y+size,size);block(r,x+size,y+size,size);
            }
            break;
        }
    }
    const std::vector<uint16_t> &decode(const std::vector<uint8_t> &packet){
        check(!failed,"Cinematic decoder must be reset after an invalid packet");
        failed=true; // A partially decoded packet cannot become future history.
        Reader r{packet};r.need(560);r.skip(8);
        const auto w=r.dword(),h=r.dword();
        check(w==width && h==height,"Cinematic frame dimensions changed");
        const unsigned sequence=r.word(),codec=r.byte(),rotate=r.byte();
        check(rotate<=2,"Invalid cinematic rotation");
        r.skip(4);
        for(auto &color:small)color=r.word();
        const auto background=r.word();r.skip(2);r.dword();
        for(auto &color:codebook)color=r.word();
        r.skip(8);
        if(!sequence){
            std::fill(frames[1].begin(),frames[1].end(),background);
            std::fill(frames[2].begin(),frames[2].end(),background);
        }
        switch(codec){
        case 0:for(auto &pixel:frames[0])pixel=r.word();break;
        case 2:
            for(unsigned y=0;y<height;y+=8)for(unsigned x=0;x<width;x+=8)block(r,x,y,8);
            break;
        case 3:frames[0]=frames[2];break;
        case 4:frames[0]=frames[1];break;
        case 5:
            r.rle(rle.data(),output.size()*2);
            for(size_t i=0;i<output.size();++i)frames[0][i]=rle[i*2]|uint16_t(rle[i*2+1])<<8;
            break;
        case 6:for(auto &pixel:frames[0])pixel=codebook[r.byte()];break;
        case 8:
            r.rle(rle.data(),output.size());
            for(size_t i=0;i<output.size();++i)frames[0][i]=codebook[rle[i]];
            break;
        default:throw std::runtime_error("Unsupported cinematic video subcodec");
        }
        output=frames[0];
        if(rotate){
            if(rotate==2)frames[1].swap(frames[2]);
            frames[0].swap(frames[2]);
        }
        failed=false;
        return output;
    }
};
CinematicVideo::CinematicVideo(unsigned w,unsigned h):impl(std::make_unique<Impl>(w,h)){}
CinematicVideo::~CinematicVideo()=default;
const std::vector<uint16_t> &CinematicVideo::decode(const std::vector<uint8_t> &packet){
    return impl->decode(packet);
}
}
