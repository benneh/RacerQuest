// SPDX-License-Identifier: AGPL-3.0-or-later
// Container field reference: FFmpeg libavformat/smush.c (LucasArts SANM).
// Field layout and gzip wrapping also checked against the owned Racer movies.
#include "cinematic_stream.hpp"
#include <array>
#include <cstring>
#include <stdexcept>
#include <zlib.h>
namespace rq {
namespace {
uint32_t be32(const uint8_t *p) {
    return uint32_t(p[0])<<24 | uint32_t(p[1])<<16 | uint32_t(p[2])<<8 | p[3];
}
uint32_t le16(const uint8_t *p) {return p[0] | uint32_t(p[1])<<8;}
uint32_t le32(const uint8_t *p) {return le16(p) | le16(p+2)<<16;}
bool tag(const uint8_t *p,const char *value) {return std::memcmp(p,value,4)==0;}
void require(bool ok,const char *message) {if(!ok)throw std::runtime_error(message);}
constexpr uint32_t maxChunk=4*1024*1024;
}
struct CinematicStream::Impl {
    gzFile file=nullptr;
    CinematicInfo metadata;
    uint64_t remaining=0;
    uint32_t frameIndex=0;
    bool finished=false;
    explicit Impl(const std::string &path) {
        file=gzopen(path.c_str(),"rb");
        require(file!=nullptr,"Cannot open cinematic");
    }
    ~Impl(){if(file)gzclose(file);}
    void raw(void *destination,size_t size) {
        auto *out=static_cast<uint8_t *>(destination);
        while(size) {
            const int count=gzread(file,out,unsigned(size));
            require(count>0,"Truncated or corrupt cinematic");
            out+=count;size-=size_t(count);
        }
    }
    void read(void *destination,size_t size) {
        require(size<=remaining,"Cinematic exceeds declared size");
        raw(destination,size);remaining-=size;
    }
    struct Chunk {std::array<uint8_t,4> name;std::vector<uint8_t> data;};
    Chunk chunk() {
        uint8_t header[8];read(header,sizeof(header));
        const uint32_t size=be32(header+4);
        require(size<=maxChunk && uint64_t(size)+(size&1)<=remaining,"Invalid cinematic chunk size");
        Chunk result;
        std::memcpy(result.name.data(),header,4);
        result.data.resize(size);
        read(result.data.data(),size);
        if(size&1){uint8_t pad;read(&pad,1);}
        return result;
    }
    template<class Callback> static void children(const std::vector<uint8_t> &data,Callback callback) {
        size_t offset=0;
        while(offset<data.size()) {
            require(data.size()-offset>=8,"Truncated cinematic subchunk");
            const auto *header=data.data()+offset;
            const uint32_t size=be32(header+4);
            offset+=8;
            require(uint64_t(size)+(size&1)<=data.size()-offset,"Cinematic subchunk exceeds frame");
            callback(header,data.data()+offset,size);
            offset+=size+(size&1);
        }
    }
    void open() {
        uint8_t header[8];raw(header,sizeof(header));
        require(tag(header,"SANM"),"Unsupported cinematic container");
        remaining=be32(header+4);
        require(remaining>=22 && remaining<=1024ull*1024*1024,"Invalid cinematic length");
        auto shdr=chunk();
        require(tag(shdr.name.data(),"SHDR") && shdr.data.size()>=22,"Missing cinematic header");
        auto *p=shdr.data.data();
        require(le16(p)==1,"Unsupported cinematic version");
        metadata.frames=le32(p+2);metadata.width=le16(p+8);metadata.height=le16(p+10);
        metadata.frameMicroseconds=le32(p+14);
        require(metadata.frames>0 && metadata.frames<=100000 &&
                metadata.width>0 && metadata.width<=2048 &&
                metadata.height>0 && metadata.height<=2048 &&
                metadata.frameMicroseconds>=10000 && metadata.frameMicroseconds<=1000000,
                "Invalid cinematic dimensions or timing");
        auto flhd=chunk();
        require(tag(flhd.name.data(),"FLHD"),"Missing cinematic stream header");
        bool video=false;
        children(flhd.data,[&](const uint8_t *name,const uint8_t *data,uint32_t size) {
            if(tag(name,"Bl16")) {
                require(size>=8 && le16(data+2)==metadata.width &&
                        le16(data+4)==metadata.height,"Inconsistent cinematic video stream");
                video=true;
            } else if(tag(name,"Wave")) {
                require(size>=8 && !metadata.sampleRate,"Invalid cinematic audio header");
                metadata.sampleRate=le32(data);metadata.channels=le32(data+4);
                require(metadata.sampleRate>=8000 && metadata.sampleRate<=96000 &&
                        metadata.channels>=1 && metadata.channels<=2,"Unsupported cinematic audio format");
            } else require(tag(name,"ANNO"),"Unknown cinematic stream");
        });
        require(video,"Cinematic has no video stream");
    }
    bool next(CinematicFrame &frame) {
        if(finished)return false;
        while(remaining) {
            auto current=chunk();
            if(!tag(current.name.data(),"FRME")) {
                require(tag(current.name.data(),"ANNO"),"Unknown cinematic top-level chunk");
                continue;
            }
            require(frameIndex<metadata.frames,"Too many cinematic frames");
            CinematicFrame result;
            result.index=frameIndex++;
            children(current.data,[&](const uint8_t *name,const uint8_t *data,uint32_t size) {
                if(tag(name,"Bl16") || tag(name,"Wave")) {
                    const bool video=tag(name,"Bl16");
                    require(video ? size>=8 : size>=13,"Truncated cinematic packet");
                    require(video || metadata.sampleRate,"Audio packet without stream header");
                    result.packets.push_back({video ? CinematicPacket::Kind::Video : CinematicPacket::Kind::Audio,
                                              std::vector<uint8_t>(data,data+size)});
                } else require(tag(name,"ANNO"),"Unknown cinematic frame packet");
            });
            frame=std::move(result);
            return true;
        }
        require(frameIndex==metadata.frames,"Cinematic frame count mismatch");
        uint8_t extra;
        const int count=gzread(file,&extra,1);
        int error=Z_OK;gzerror(file,&error);
        require(count==0 && (error==Z_OK || error==Z_STREAM_END),"Cinematic trailing data or gzip checksum failure");
        finished=true;
        return false;
    }
};
CinematicStream::CinematicStream(const std::string &path):impl(std::make_unique<Impl>(path)){impl->open();}
CinematicStream::~CinematicStream()=default;
const CinematicInfo &CinematicStream::info() const{return impl->metadata;}
bool CinematicStream::next(CinematicFrame &frame){return impl->next(frame);}
}
