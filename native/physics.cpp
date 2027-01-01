// SPDX-License-Identifier: AGPL-3.0-or-later
// Adapted from SW_RACER_RE/src/Swr/swrRace.c and src/General/stdMath.c.
// Exact reference revision is recorded in dependencies.lock.json.
// Isolated handling functions; not yet a complete vehicle simulation.
#include "race_hud.hpp"
#include "physics.hpp"
#include "watto_behavior.hpp"
#include "career.hpp"
#include "energy_binder.hpp"
#include "engine_plume.hpp"
#include "pod_cables.hpp"
#include "racer_data.hpp"
#include "frontend.hpp"
#include "frontend_font.hpp"
#include "frontend_profile.hpp"
#include "frontend_start.hpp"
#include "frontend_course_options.hpp"
#include "garage_craft_surface.hpp"
#include "garage_effects.hpp"
#include "cantina_background.hpp"
#include "frontend_taunt.hpp"
#include "frontend_vehicle_intro.hpp"
#include <cstring>
namespace rq {
namespace {
constexpr uint32_t AI = 0x80, BRAKING = 0x200, BOOSTING = 0x800000, ZOFF = 0x4000000;
constexpr uint32_t BOOST_START = 0x2000, FINISHED = 0x2000000, GROUNDED = 0x8000000, IMMUNITY = 0x10000000;
uint16_t le16(const Bytes &b, size_t p) {
    return uint16_t(b.u8(p)) | (uint16_t(b.u8(p + 1)) << 8);
}
uint32_t le32(const Bytes &b, size_t p) {
    return uint32_t(le16(b, p)) | (uint32_t(le16(b, p + 2)) << 16);
}
} // namespace
static size_t originalFileOffset(const Bytes &b, uint32_t va, size_t bytes) {
    if (le16(b, 0) != 0x5a4d)
        throw std::runtime_error("Expected DOS header");
    size_t pe = le32(b, 0x3c);
    if (le32(b, pe) != 0x4550 || le16(b, pe + 4) != 0x14c)
        throw std::runtime_error("Expected x86 PE");
    unsigned count = le16(b, pe + 6), optionalSize = le16(b, pe + 20);
    size_t optional = pe + 24;
    if (le16(b, optional) != 0x10b || count > 96 || optionalSize < 32)
        throw std::runtime_error("Unsupported PE layout");
    uint32_t base = le32(b, optional + 28);
    if (va < base)
        throw std::runtime_error("Unexpected PE image base");
    uint32_t rva = va - base;
    size_t sections = optional + optionalSize;
    size_t offset = 0;
    for (unsigned i = 0; i < count; i++) {
        size_t s = sections + i * 40;
        uint32_t addr = le32(b, s + 12), size = le32(b, s + 16), raw = le32(b, s + 20);
        if (rva >= addr && rva - addr <= size && bytes <= size - (rva - addr)) {
            offset = size_t(raw) + (rva - addr);
            break;
        }
    }
    if (!offset)
        throw std::runtime_error("Missing pod handling table");
    b.check(offset, bytes);
    return offset;
}
FrontendFonts readFrontendFonts(const std::string &executable) {
    const auto b=Bytes::read(executable);
    FrontendFonts fonts;
    constexpr uint32_t addresses[]={0x4bf918,0x4bf8b0,0x4bf848,0x4bf8b0,0x4bf980,0x4bf918,0x4bf7e0};
    for(unsigned slot=0;slot<fonts.size();++slot) {
        auto &font=fonts[slot];const auto at=originalFileOffset(b,addresses[slot],0x68);
        const auto count=le32(b,at+4);font.first=b.u8(at+0x5a);font.last=b.u8(at+0x5b);font.lineHeight=le16(b,at+0x4c);
        if(count<1||count>20||font.first>font.last)throw std::runtime_error("Invalid original font header");
        for(unsigned page=0;page<count;++page) {
            const auto pixels=originalFileOffset(b,le32(b,at+8+page*4),4096);
            Texture texture;texture.width=64;texture.height=128;texture.rgba.resize(64*128*4,255);
            texture.clampS=texture.clampT=true;
            // Retail format3/size0 creates white RGBA4444 with two alpha nibbles per byte.
            for(unsigned p=0;p<8192;++p)texture.rgba[p*4+3]=((b.u8(pixels+p/2)>>(p%2?0:4))&15)*17;
            font.pages.push_back(std::move(texture));
        }
        const auto table=originalFileOffset(b,le32(b,at+0x5c),(font.last-font.first+1)*16);
        for(unsigned ch=font.first;ch<=font.last;++ch) {
            const auto p=table+(ch-font.first)*16;FrontendGlyph g;
            g.page=int8_t(b.u8(p));g.flags=b.u8(p+1);g.advance=int16_t(le16(b,p+2));
            g.offsetY=int16_t(le16(b,p+4));g.offsetX=int16_t(le16(b,p+6));
            g.u=int16_t(le16(b,p+8));g.v=int16_t(le16(b,p+10));
            g.width=int16_t(le16(b,p+12));g.height=int16_t(le16(b,p+14));
            if(g.page>=0&&g.u>=0&&(unsigned(g.page)>=count||g.v<0||g.width<0||g.height<0||
               g.u+g.width>64||g.v+g.height>128))throw std::runtime_error("Invalid original glyph bounds");
            font.glyphs.push_back(g);
        }
    }
    return fonts;
}
FrontendCeremonyMetadata readFrontendCeremonyMetadata(const std::string &executable) {
    const auto b=Bytes::read(executable);FrontendCeremonyMetadata result;
    for(unsigned i=0;i<23;++i) {
        const auto bits=le32(b,originalFileOffset(b,0x4c2720+i*0x34,4));
        std::memcpy(&result.phaseRates[i],&bits,4);
        result.delayedPilotCue[i]=int16_t(le16(b,originalFileOffset(b,0x4c4a68+i*2,2)));
        if(!std::isfinite(result.phaseRates[i])||result.phaseRates[i]<=0||result.phaseRates[i]>1000)
            throw std::runtime_error("Invalid ceremony pilot rate");
    }
    for(unsigned i=0;i<4;++i)result.announcer[i]=int32_t(le32(b,originalFileOffset(b,0x4c0298+i*4,4)));
    return result;
}
FrontendProfileLabels readFrontendProfileLabels(const std::string &executable) {
    const auto bytes=Bytes::read(executable);auto text=[&](uint32_t va) {
        const auto at=originalFileOffset(bytes,va,1);std::string result;
        for(unsigned i=0;i<512;++i){const auto ch=bytes.u8(at+i);if(!ch)break;result+=char(ch);}
        if(result.rfind("/MONDOTEXT_",0)==0){const auto slash=result.find('/',1);if(slash!=std::string::npos)result.erase(0,slash+1);}return result;
    };
    return {text(0x4b5bcc),text(0x4b5c1c),text(0x4b5bf0),text(0x4b5dac),text(0x4b5dc8),
        text(0x4b2214),text(0x4b22c4),text(0x4b2098),text(0x4b20b0),text(0x4b4f50)};
}
FrontendStartLabels readFrontendStartLabels(const std::string &executable) {
    const auto bytes=Bytes::read(executable);auto text=[&](uint32_t va) {
        std::string value;for(unsigned i=0;i<512;++i){const auto ch=bytes.u8(originalFileOffset(bytes,va+i,1));if(!ch) {
            if(value.rfind("/MONDOTEXT_",0)==0){const auto slash=value.find('/',1);if(slash!=std::string::npos)value.erase(0,slash+1);}return value;
        }value+=char(ch);}throw std::runtime_error("Unterminated original start label");
    };
    struct Spec {unsigned kind,id,font;int x,y,w,h;unsigned flags,va;};
    // Owned SettingsMenu factory arguments; text remains in the installed EXE.
    const Spec specs[]{
        {3,14,6,150,150,340,25,0x100000,0x4b6072},
        {3,12,6,150,190,340,25,0x100000,0x4b6046},
        {3,13,6,150,230,340,25,0x100000,0x4b6026},
        {3,15,6,0,350,180,25,0x10000,0x4b60a2},
        {3,16,6,0,390,180,25,0x1020000,0x4b5d90},
        {2,1,4,320,470,0,0,0x10000,0x4b5fa6},
        {2,10000,4,46,138,0,0,0x0,0x4b5f84},
        {2,10001,4,85,200,0,0,0x0,0x4b5f7c},
        {2,10002,4,119,129,0,0,0x0,0x4b5f70},
        {2,10003,4,141,89,0,0,0x0,0x4b5f64},
        {2,10004,4,145,216,0,0,0x0,0x4b5f58},
        {2,10005,4,186,191,0,0,0x0,0x4b5f4c},
        {2,10006,4,200,95,0,0,0x0,0x4b5f40},
        {2,10007,4,221,205,0,0,0x0,0x4b5f34},
        {2,10008,4,238,104,0,0,0x0,0x4b5f28},
        {2,10009,4,268,145,0,0,0x0,0x4b5f1c},
        {2,10010,4,271,93,0,0,0x0,0x4b5f10},
        {2,10011,4,290,217,0,0,0x0,0x4b5f04},
        {2,10012,4,309,107,0,0,0x0,0x4b5ef4},
        {2,10013,4,347,199,0,0,0x0,0x4b5ee8},
        {2,10014,4,359,85,0,0,0x0,0x4b5edc},
        {2,10015,4,380,178,0,0,0x0,0x4b5ed0},
        {2,10016,4,394,203,0,0,0x0,0x4b5ec4},
        {2,10017,4,412,93,0,0,0x0,0x4b5eb8},
        {2,10018,4,441,119,0,0,0x0,0x4b5eac},
        {2,10019,4,454,194,0,0,0x0,0x4b5ea0},
        {2,10020,4,466,92,0,0,0x0,0x4b5e94},
        {2,10021,4,510,183,0,0,0x0,0x4b5e8c},
        {2,10022,4,519,90,0,0,0x0,0x4b5e80},
        {2,10023,4,564,213,0,0,0x0,0x4b5e74},
        {2,10024,4,572,85,0,0,0x0,0x4b5e68},
        {2,10025,6,320,60,0,0,0x10000,0x4b5e5a},
        {2,10026,4,298,18,0,0,0x0,0x4b5e42},
        {2,10027,4,295,70,0,0,0x0,0x4b5e2a},
    };
    FrontendStartLabels result;
    for(const auto &w:specs)result.widgets.push_back({static_cast<FrontendProfileWidget::Kind>(w.kind),w.id,int(w.font),
        {w.x,w.y,w.w?w.x+w.w-1:w.x,w.h?w.y+w.h-1:w.y},w.flags,text(w.va)});
    result.profileHeadings={text(0x4b2180),text(0x4b2144)};result.quitPrompt=text(0x4b205c);
    result.noNetworkTitle=text(0x4b20c8);result.noNetworkMessage=text(0x4b20e8);result.noNetworkOk=text(0x4b212c);return result;
}
FrontendFinishLabels readFrontendFinishLabels(const std::string &executable) {
    const auto b=Bytes::read(executable);FrontendFinishLabels result;
    auto text=[&](uint32_t address) {
        std::string value;bool terminated=false;
        for(unsigned n=0;n<128;++n) {
            const auto c=b.u8(originalFileOffset(b,address+n,1));if(!c){terminated=true;break;}
            if(c<32||c>126)throw std::runtime_error("Invalid finish label");value+=char(c);
        }
        if(!terminated||value.rfind("/SCREENTEXT_",0)!=0)throw std::runtime_error("Invalid finish localization label");
        const auto slash=value.find('/',1);if(slash==std::string::npos)throw std::runtime_error("Invalid finish label token");return value.substr(slash+1);
    };
    result.lap=text(0x4c7038);result.total=text(0x4c7014);
    const uint32_t suffix[]={0x4c6ffc,0x4c6fe4,0x4c6fcc,0x4c6fb4};for(unsigned i=0;i<4;++i)result.suffix[i]=text(suffix[i]);return result;
}
RaceHudLabels readRaceHudLabels(const std::string &executable) {
    const auto b=Bytes::read(executable);
    auto text=[&](uint32_t address) {
        std::string value;bool terminated=false;
        for(unsigned n=0;n<128;++n) {
            const auto c=b.u8(originalFileOffset(b,address+n,1));if(!c){terminated=true;break;}
            if(c<32||c>126)throw std::runtime_error("Invalid race display label");value+=char(c);
        }
        if(!terminated||value.rfind("/SCREENTEXT_",0)!=0)throw std::runtime_error("Invalid race display label");
        const auto slash=value.find('/',1);if(slash==std::string::npos)throw std::runtime_error("Invalid race display label token");
        return value.substr(slash+1);
    };
    return {text(0x4c6eb8),text(0x4c6e98),text(0x4c6e74),text(0x4c6e58),text(0x4c6e28),text(0x4c6e10),text(0x4c6de4),
            text(0x4c6f84),text(0x4c6f64),text(0x4c6f40),text(0x4c6f24),text(0x4c6eec),text(0x4c6f08)};
}
FrontendResultsLabels readFrontendResultsLabels(const std::string &executable) {
    const auto b=Bytes::read(executable);FrontendResultsLabels result;
    auto text=[&](uint32_t address) {
        if(address>UINT32_MAX-128)throw std::runtime_error("Invalid results text pointer");
        std::string value;bool terminated=false;
        for(unsigned n=0;n<128;++n) {
            const auto c=b.u8(originalFileOffset(b,address+n,1));
            if(!c){terminated=true;break;}if(c<32||c>126)throw std::runtime_error("Invalid results text");value+=char(c);
        }
        if(!terminated)throw std::runtime_error("Unterminated results text");
        if(value.rfind("/SCREENTEXT_",0)==0) {
            const auto slash=value.find('/',1);if(slash==std::string::npos)throw std::runtime_error("Invalid results localization token");
            value.erase(0,slash+1);
        }
        while(value.size()>=2&&value[0]=='~'&&(value[1]=='~'||value[1]=='c'||value[1]=='s'))value.erase(0,2);
        if(value.find('~')!=std::string::npos)throw std::runtime_error("Unsupported results text markup");return value;
    };
    result.title=text(0x4c0d74);result.prize=text(0x4c0d30);
    if(result.title.empty()||result.prize.find("%d")==std::string::npos)throw std::runtime_error("Missing results labels");
    for(unsigned pilot=0;pilot<23;++pilot) {
        const auto at=originalFileOffset(b,0x4c2700+pilot*0x34,0x34);
        result.portraitIds[pilot]=le32(b,at+0x28);
        const auto first=text(le32(b,at+0x14)),last=text(le32(b,at+0x18));
        result.names[pilot]=first+(last.empty()?"":" "+last);
        if(result.names[pilot].empty()||result.names[pilot].size()>64||result.portraitIds[pilot]>4095)
            throw std::runtime_error("Invalid results portrait metadata");
    }
    return result;
}
FrontendCourseInfoLabels readFrontendCourseInfoLabels(const std::string &executable) {
    const auto bytes=Bytes::read(executable);FrontendCourseInfoLabels result;
    auto text=[&](uint32_t address) {
        std::string value;bool terminated=false;
        for(unsigned n=0;n<256;++n) {
            const auto ch=bytes.u8(originalFileOffset(bytes,address+n,1));if(!ch){terminated=true;break;}
            if(ch<32||ch>126)throw std::runtime_error("Invalid course information text");value+=char(ch);
        }
        if(!terminated)throw std::runtime_error("Unterminated course information text");
        if(!value.empty()&&value.front()=='/') {const auto slash=value.find('/',1);if(slash==std::string::npos)throw std::runtime_error("Invalid course information localization");value.erase(0,slash+1);}
        return value;
    };
    result.title=text(0x4c0bc0);result.pilot=text(0x4c0fa4);result.holder=text(0x4c0d24);result.favorite=text(0x4c0f7c);
    result.missing=text(0x4c1398);result.precise=text(0x4c3e54);result.records={text(0x4c13ac),text(0x4c13d0)};
    result.minimum={text(0x4c0f40),text(0x4c0f04)};
    result.tournament=text(0x4c0df0);result.freePlay=text(0x4c0d90);result.race=text(0x4c0924);result.fourth=text(0x4c0908);
    result.circuits={text(0x4c0eb0),text(0x4c0e7c),text(0x4c0e48),text(0x4c0e10)};
    const auto bits=le32(bytes,originalFileOffset(bytes,0x4ac900,4));std::memcpy(&result.recordLimit,&bits,4);
    const uint32_t tracks[]{0x4c1728,0x4c1700,0x4c16dc,0x4c16bc,0x4c1694,0x4c166c,0x4c1648,0x4c1628,0x4c1604,0x4c15e0,0x4c15bc,0x4c15a4,0x4c1584,0x4c1560,0x4c1538,0x4c151c,0x4c14f4,0x4c14d0,0x4c14ac,0x4c1490,0x4c1470,0x4c1450,0x4c1430,0x4c1414,0x4c13f0};
    for(unsigned i=0;i<25;++i) {
        result.tracks[i]=text(tracks[i]);result.favorites[i]=bytes.u8(originalFileOffset(bytes,0x4bfef2+i*12,1));
        if(result.tracks[i].empty()||result.favorites[i]>=23)throw std::runtime_error("Invalid course information catalog");
    }
    for(unsigned i=0;i<23;++i) {
        const auto at=originalFileOffset(bytes,0x4c2700+i*0x34,0x34);auto value=result.pilot;
        for(unsigned column=0;column<2;++column) {
            const auto pos=value.find("%s");if(pos==std::string::npos)throw std::runtime_error("Invalid course pilot format");
            value.replace(pos,2,text(le32(bytes,at+0x14+column*4)));
        }
        if(value.find('%')!=std::string::npos)throw std::runtime_error("Unsupported course pilot format");
        result.pilots[i]=std::move(value);result.portraits[i]=le32(bytes,at+0x28);
    }
    if(!std::isfinite(result.recordLimit)||result.recordLimit<1||result.recordLimit>60000)throw std::runtime_error("Invalid course record limit");return result;
}
FrontendCourseWinningsLabels readFrontendCourseWinningsLabels(const std::string &executable) {
    const auto bytes=Bytes::read(executable);FrontendCourseWinningsLabels result;
    auto text=[&](uint32_t address) {
        std::string value;bool terminated=false;
        for(unsigned n=0;n<128;++n) {
            const auto ch=bytes.u8(originalFileOffset(bytes,address+n,1));if(!ch){terminated=true;break;}
            if(ch<32||ch>126)throw std::runtime_error("Invalid course option text");value+=char(ch);
        }
        if(!terminated||value.empty())throw std::runtime_error("Unterminated course option text");
        if(value.front()=='/') {const auto slash=value.find('/',1);if(slash==std::string::npos)throw std::runtime_error("Invalid course localization token");value.erase(0,slash+1);}
        return value;
    };
    result.winnings=text(0x4c111c);result.amount=text(0x4c10bc);
    const uint32_t purses[]{0x4c1184,0x4c1164,0x4c113c},places[]{0x4c1100,0x4c10e4,0x4c10c8,0x4c0908};
    for(unsigned i=0;i<3;++i)result.purses[i]=text(purses[i]);for(unsigned i=0;i<4;++i)result.places[i]=text(places[i]);
    result.mirror=text(0x4c11d4);result.on=text(0x4c11bc);result.off=text(0x4c11a0);
    result.laps=text(0x4c1098);result.racers=text(0x4c1078);result.aiSpeed=text(0x4c1000);result.number=text(0x4c10b4);
    const uint32_t speeds[]{0x4c105c,0x4c103c,0x4c1020};for(unsigned i=0;i<3;++i)result.speeds[i]=text(speeds[i]);return result;
}
FrontendHubLabels readFrontendHubLabels(const std::string &executable) {
    const auto bytes=Bytes::read(executable);FrontendHubLabels result;
    const uint32_t addresses[]={0x4c0a60,0x4c0a40,0x4c0a18,0x4c09f0,0x4c09d0,0x4c09b0,0x4c098c,0x4c0968,0x4c094c};
    for(unsigned i=0;i<9;++i) {
        auto &label=i?result.actions[i-1]:result.title;std::string raw;bool terminated=false;
        for(unsigned n=0;n<128;++n) {
            const auto ch=bytes.u8(originalFileOffset(bytes,addresses[i]+n,1));
            if(!ch){terminated=true;break;}
            if(ch<32||ch>126)throw std::runtime_error("Invalid main-menu label");raw+=char(ch);
        }
        if(!terminated||raw.rfind("/SCREENTEXT_",0)!=0)throw std::runtime_error("Invalid main-menu localization token");
        const auto slash=raw.find('/',1);if(slash==std::string::npos)throw std::runtime_error("Unterminated main-menu localization token");
        raw.erase(0,slash+1);
        while(raw.size()>=2&&raw[0]=='~') {
            const char code=raw[1];raw.erase(0,2);
            if(code=='c')label.centered=true;
            else if(code=='s')label.shadow=true;
            else if(code=='f'&&!raw.empty()&&raw[0]>='0'&&raw[0]<='6'){label.font=raw[0]-'0';raw.erase(0,1);}
            else throw std::runtime_error("Unsupported main-menu text format");
        }
        if(raw.empty()||raw.find('~')!=std::string::npos)throw std::runtime_error("Unsupported main-menu text");
        label.text=std::move(raw);
    }
    return result;
}
static void readOriginalWords(const std::string &executable, uint32_t va, uint32_t *values, unsigned n) {
    const auto b = Bytes::read(executable);
    const size_t offset = originalFileOffset(b, va, size_t(n) * 4);
    for (unsigned i = 0; i < n; ++i)
        values[i] = le32(b, offset + i * 4);
}
static void readOriginalFloats(const std::string &executable, uint32_t va, float *values, unsigned n) {
    std::vector<uint32_t> words(n);
    readOriginalWords(executable, va, words.data(), n);
    for (unsigned i = 0; i < n; ++i) {
        std::memcpy(&values[i], &words[i], 4);
        if (!std::isfinite(values[i]))
            throw std::runtime_error("Invalid pod handling value");
    }
}
PodCableAttachments readPodCableAttachments(const std::string &executable, unsigned index) {
    if (index >= 23)
        throw std::runtime_error("Pod index out of range");
    float values[6];
    readOriginalFloats(executable, 0x4c70ac + index * 0x6c, values, 6);
    return {{values[0], values[1], values[2]}, {values[3], values[4], values[5]}};
}
std::array<FrontendCamera, 40> readFrontendCameras(const std::string &executable) {
    // Original maybeUICameraPlacements: 40 entries, two vec3 then two flags.
    std::array<FrontendCamera, 40> result;
    uint32_t words[40 * 8];
    readOriginalWords(executable, 0x4c4010, words, 40 * 8);
    for (unsigned i = 0; i < result.size(); ++i) {
        float values[6];
        std::memcpy(values, words + i * 8, sizeof(values));
        for (float value : values)
            if (!std::isfinite(value))
                throw std::runtime_error("Invalid front-end camera value");
        result[i] = {{values[0], values[1], values[2]}, {values[3], values[4], values[5]}};
    }
    return result;
}
FrontendShopProfile readFrontendShopProfile(const std::string &executable) {
    FrontendShopProfile p;float v[3];readOriginalFloats(executable,0x4c4558,v,3);p.counter={v[0],v[1],v[2]};
    readOriginalFloats(executable,0x4c4564,v,3);p.detailOffset={v[0],v[1],v[2]};
    readOriginalFloats(executable,0x4ac7ac,&p.centerX,1);readOriginalFloats(executable,0x4ac850,&p.centerY,1);
    readOriginalFloats(executable,0x4ac9bc,&p.radius,1);readOriginalFloats(executable,0x4ac800,&p.headingOffset,1);
    if(std::abs(p.radius)<.01f||std::abs(p.radius)>10000)throw std::runtime_error("Invalid original shop radius");
    return p;
}
std::array<FrontendActorProfile,5> readFrontendShopActors(const std::string &executable) {
    std::array<FrontendActorProfile,5> result;
    float centerX,centerY,radius,epsilon;
    readOriginalFloats(executable,0x4acfa0,&centerX,1);readOriginalFloats(executable,0x4ad0c0,&centerY,1);
    readOriginalFloats(executable,0x4ad0e4,&radius,1);readOriginalFloats(executable,0x4ad588,&epsilon,1);
    for(unsigned i=0;i<result.size();++i) {
        auto &p=result[i];p.model=i?109:110;p.scale=i?.3f:.24f;p.speed=i&&i<4?.8f:1.f;
        p.loop=i==0;p.transition=i?.2f:.1f;p.loopTransition=i?.2f:0;
        uint32_t timing;float rate;
        readOriginalWords(executable,i?0x4c25a8+16*4:0x4c2658,&timing,1);
        readOriginalFloats(executable,i?0x4ad660:0x4ad664,&rate,1);
        p.start=int16_t(timing&65535)*rate;p.end=int16_t(timing>>16)*rate;
        if(i) {
            p.start=p.end-epsilon;const double angle=double((30-int(i))*10)*3.14159265358979323846/180;
            p.position={centerX-float(std::cos(angle))*radius,centerY-float(std::sin(angle))*radius,-60};
        } else {
            float v[3];readOriginalFloats(executable,0x4c4540,v,3);p.position={v[0],v[1],v[2]};
        }
        p.heading=float(std::atan2(double(p.position.x-centerX),double(centerY-p.position.y))*180/3.14159265358979323846);
        if(p.start<0||p.end<=p.start||p.end>120||!std::isfinite(p.heading))throw std::runtime_error("Invalid shop actor metadata");
    }
    return result;
}
FrontendActorProfile readFrontendShopReaction(const std::string &executable,bool accepted) {
    auto p=readFrontendShopActors(executable)[0];uint32_t timing;float rate;
    readOriginalWords(executable,0x4c2658+(accepted?3:1)*4,&timing,1);
    readOriginalFloats(executable,0x4ad664,&rate,1);
    p.start=int16_t(timing&65535)*rate;p.end=int16_t(timing>>16)*rate;p.loop=false;
    if(p.start<0||p.end<=p.start||p.end>120)throw std::runtime_error("Invalid Watto reaction timing");
    return p;
}
GarageEffectMetadata readGarageEffectMetadata(const std::string &executable) {
    uint32_t timing;float rate;readOriginalWords(executable,0x4c25f8,&timing,1);readOriginalFloats(executable,0x4ad01c,&rate,1);
    GarageEffectMetadata result{double(int16_t(timing&65535))*rate,double(int16_t(timing>>16))*rate};
    if(!std::isfinite(result.begin)||result.begin<0||result.end<=result.begin||result.end>120)throw std::runtime_error("Invalid garage welding gate");
    return result;
}
std::array<std::string,23> readFrontendTauntLines(const std::string &executable) {
    const auto bytes=Bytes::read(executable);std::array<std::string,23> result;uint32_t pointers[23];readOriginalWords(executable,0x4c0238,pointers,23);
    for(unsigned i=0;i<23;++i) {
        bool terminated=false;
        for(unsigned n=0;n<512;++n) {
            const auto ch=bytes.u8(originalFileOffset(bytes,pointers[i]+n,1));if(!ch){terminated=true;break;}
            if(ch<32||ch>126)throw std::runtime_error("Invalid original taunt text");result[i]+=char(ch);
        }
        if(!terminated||result[i].rfind("~f4~o~c",0)!=0)throw std::runtime_error("Unsupported original taunt style");
    }
    return result;
}
FrontendTauntMetadata readFrontendTauntMetadata(const std::string &executable) {
    FrontendTauntMetadata result;float windows[3];
    readOriginalFloats(executable,0x4ac788,&result.rate,1);
    readOriginalFloats(executable,0x4ac968,windows,3);
    result.rivalUpper=windows[0];result.rivalLower=windows[1];result.playerLower=windows[2];
    readOriginalFloats(executable,0x4ac78c,&result.playerUpper,1);
    uint32_t words[2];double spacing;readOriginalWords(executable,0x4ac860,words,2);std::memcpy(&spacing,words,8);result.podSpacing=float(spacing);
    if(result.rate<=0||result.rate>10||result.rivalUpper>5||result.rivalLower>=result.rivalUpper||
       result.playerUpper>result.rivalLower||result.playerLower>=result.playerUpper||result.playerLower<0||
       !std::isfinite(spacing)||std::abs(spacing)>10000)throw std::runtime_error("Invalid original taunt metadata");
    return result;
}
FrontendVehicleIntroMetadata readFrontendVehicleIntroMetadata(const std::string &executable) {
    FrontendVehicleIntroMetadata m;float v[3];
    auto point=[&](uint32_t at){readOriginalFloats(executable,at,v,3);return Vec3{v[0],v[1],v[2]};};
    m.initialEye=point(0x4c44dc);m.initialTarget=point(0x4c44fc);m.platformTarget=point(0x4c449c);m.finalEye=point(0x4c4490);m.walkTarget=point(0x4c451c);m.restorePosition=point(0x4c457c);
    readOriginalFloats(executable,0x4ac86c,&m.randomScale,1);readOriginalFloats(executable,0x4ac944,&m.randomRange,1);
    readOriginalFloats(executable,0x4ac948,&m.heightScale,1);readOriginalFloats(executable,0x4ac94c,&m.lookSubtract,1);readOriginalFloats(executable,0x4ac8cc,&m.planetScale,1);
    readOriginalFloats(executable,0x4ad050,&m.headingRange,1);
    uint32_t pilots[23*13];readOriginalWords(executable,0x4c2720,pilots,23*13);
    for(unsigned i=0;i<23;++i){std::memcpy(&m.pilotHeights[i],&pilots[i*13],4);if(!std::isfinite(m.pilotHeights[i])||m.pilotHeights[i]<=0||m.pilotHeights[i]>1000)throw std::runtime_error("Invalid intro pilot height");}
    if(m.randomScale<=0||m.randomScale>1||m.randomRange!=8||m.heightScale<=0||m.heightScale>10||m.planetScale<=0||m.planetScale>1)throw std::runtime_error("Invalid original vehicle-intro metadata");
    return m;
}
CantinaBackgroundMetadata readCantinaBackgroundMetadata(const std::string &executable) {
    CantinaBackgroundMetadata result;float positions[15];
    readOriginalFloats(executable,0x4c4570,positions,15);
    result.actors[0].position={positions[0],positions[1],positions[2]};
    result.standingPosition={positions[3],positions[4],positions[5]};
    for(unsigned i=0;i<3;++i)result.seats[i]={positions[6+i*3],positions[7+i*3],positions[8+i*3]};
    readOriginalFloats(executable,0x4ad050,&result.headingRange,1);
    auto &first=result.actors[0];first.model=244;first.scale=.23f;first.heading=190.08f;
    first.start=.0666f;first.end=5.0616f;first.transition=0;first.loopTransition=.2f;
    auto &second=result.actors[1];second.model=247;second.scale=1.5f;second.speed=.5f;second.transition=0;second.loopTransition=.2f;
    uint32_t timing;float rate;readOriginalWords(executable,0x4c2698+3*4,&timing,1);readOriginalFloats(executable,0x4ad664,&rate,1);
    second.start=int16_t(timing&65535)*rate;second.end=int16_t(timing>>16)*rate;
    if(second.start<0||second.end<=second.start||second.end>120||result.headingRange<=0||result.headingRange>360)throw std::runtime_error("Invalid cantina background metadata");
    return result;
}
GarageDisplayLod readGarageDisplayLod(const std::string &executable) {
    GarageDisplayLod result;
    readOriginalFloats(executable,0x4c0088,result.cockpit.data(),4);
    readOriginalFloats(executable,0x4c0098,result.engine.data(),4);
    return result;
}
FrontendActorProfile readFrontendDroidProfile(const std::string &executable,unsigned index,int state) {
    if(index>=4||(state!=2&&state!=3&&state!=4&&state!=5&&state!=6&&state!=7&&state!=8&&state!=9&&state!=10&&state!=11&&state!=13&&state!=14&&state!=15&&state!=16))throw std::runtime_error("Invalid droid state");
    auto p=readFrontendShopActors(executable)[index+1];
    const unsigned clip=state==6?11:state==7?19:state==8?20:state==9?21:state==13?3:state==14?4:state==15?5:state==16?0:state==3?14:state==2?15:state==10?8:state==11?9:16;uint32_t timing;float rate,epsilon;
    readOriginalWords(executable,0x4c25a8+clip*4,&timing,1);readOriginalFloats(executable,0x4ad660,&rate,1);
    readOriginalFloats(executable,0x4ad588,&epsilon,1);
    p.start=int16_t(timing&65535)*rate;p.end=int16_t(timing>>16)*rate;
    if(state==5)p.start=p.end-epsilon;
    if(state==11){p.loop=true;p.transition=p.loopTransition=0;}
    if(state==16)p.loop=false;
    if(state==7||state==8||state==9||state==13||state==14||state==15) {
        p.loop=state==8||state==14;
        if(state!=7&&state!=13)p.transition=0;
    }
    if(p.start<0||p.end<=p.start||p.end>120)throw std::runtime_error("Invalid sale-droid clip");
    return p;
}
std::array<Vec3,3> readFrontendDroidRoute(const std::string &executable) {
    float values[9];readOriginalFloats(executable,0x4c4510,values,9);std::array<Vec3,3> route;
    for(unsigned i=0;i<3;++i)route[i]={values[i*3],values[i*3+1],values[i*3+2]};
    return route;
}
WattoRoute readWattoRoute(const std::string &executable) {
    float values[9];readOriginalFloats(executable,0x4c4534,values,9);WattoRoute route;
    for(unsigned i=0;i<3;++i)route[i]={values[i*3],values[i*3+1],values[i*3+2]};
    return route;
}
std::array<FrontendActorProfile,11> readWattoProfiles(const std::string &executable) {
    const auto base=readFrontendShopActors(executable)[0];
    const unsigned clips[]{0,0,11,12,15,0,3,1,13,14,2};
    uint32_t timing[16];float rate;readOriginalWords(executable,0x4c2658,timing,16);readOriginalFloats(executable,0x4ad664,&rate,1);
    std::array<FrontendActorProfile,11> profiles;
    for(unsigned i=0;i<profiles.size();++i) {
        auto p=base;const auto t=timing[clips[i]];p.start=int16_t(t&65535)*rate;p.end=int16_t(t>>16)*rate;
        p.loop=i==0||i==1||i==3||i==5;
        if(p.start<0||p.end<=p.start||p.end>120)throw std::runtime_error("Invalid Watto clip timing");
        profiles[i]=p;
    }
    return profiles;
}
CareerRules readCareerRules(const std::string &executable) {
    CareerRules rules;
    uint32_t count;
    readOriginalWords(executable, 0x4bfee0, &count, 1);
    for (unsigned i = 0; i < 4; ++i)
        rules.counts[i] = uint8_t(count >> (i * 8));
    if (rules.counts != std::array<uint8_t, 4>{{7, 7, 7, 4}})
        throw std::runtime_error("Unsupported circuit table");
    readOriginalWords(executable, 0x4c0018, rules.trackIds.data(), 28);
    uint32_t courses[75];
    readOriginalWords(executable, 0x4bfee8, courses, 75);
    for (unsigned i = 0; i < 25; ++i)
        rules.courses[i] = {courses[i * 3], courses[i * 3 + 1], (courses[i * 3 + 2] >> 16) & 255};
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned t = 0; t < rules.counts[c]; ++t)
            if (rules.trackIds[c * 7 + t] >= 25)
                throw std::runtime_error("Invalid career track mapping");
    return rules;
}
std::array<CareerUpgrade, 42> readCareerUpgrades(const std::string &executable) {
    const auto b = Bytes::read(executable);
    std::array<CareerUpgrade, 42> items;
    for (unsigned i = 0; i < 42; ++i) {
        const auto at = originalFileOffset(b, 0x4c1cb8 + i * 16, 16);
        auto &item = items[i];
        item.id = b.u8(at);
        item.level = b.u8(at + 1);
        item.requirement = b.u8(at + 2);
        item.category = b.u8(at + 3);
        item.price = int(le32(b, at + 4));
        item.model = le32(b, at + 8);
        if (item.category != i / 6 || item.level != i % 6 || item.price < 0 || item.price > 1000000)
            throw std::runtime_error("Invalid original upgrade catalog");
        const auto pointer = le32(b, at + 12);
        bool terminated = false;
        for (unsigned j = 0; j < 256; ++j) {
            const auto ch = b.u8(originalFileOffset(b, pointer + j, 1));
            if (!ch) {
                terminated = true;
                break;
            }
            if (ch < 32 || ch > 126)
                throw std::runtime_error("Invalid upgrade name");
            item.name += char(ch);
        }
        if (!terminated)
            throw std::runtime_error("Unterminated upgrade name");
        if (!item.name.empty() && item.name[0] == '/') {
            auto delimiter = item.name.find('/', 1);
            if (delimiter != std::string::npos)
                item.name.erase(0, delimiter + 1);
        }
        if (item.name.compare(0, 2, "~~") == 0)
            item.name.erase(0, 2);
    }
    return items;
}
PodCableTemplate readPodCableTemplate(const std::string &executable) {
    float positions[18], colors[24];
    readOriginalFloats(executable, 0x4c7c30, positions, 18);
    readOriginalFloats(executable, 0x4c7c78, colors, 24);
    PodCableTemplate data;
    for (unsigned i = 0; i < 6; ++i) {
        data.positions[i] = {positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]};
        std::copy_n(colors + i * 4, 4, data.colors[i].begin());
    }
    return data;
}
Vec3 readEnergyBinderAttachment(const std::string &executable, unsigned pilot) {
    if (pilot >= 23)
        throw std::runtime_error("Pod index out of range");
    float values[3];
    readOriginalFloats(executable, 0x4c70c4 + pilot * 0x6c, values, 3);
    return {values[0], values[1], values[2]};
}
EnginePlumeProfile readEnginePlumeProfile(const std::string &executable, unsigned pilot) {
    if (pilot >= 23)
        throw std::runtime_error("Pod index out of range");
    float values[4];
    readOriginalFloats(executable, 0x4c70dc + pilot * 0x6c, values, 4);
    return {{values[0], values[1], values[2]}, values[3]};
}
Mat4 originalPodCableTransform(const PodCableAttachments &anchors, const Mat4 &cockpit, const Mat4 &engine,
                               float side, float engineLevel) {
    const Vec3 a = cockpit.point({anchors.cockpit.x * side, anchors.cockpit.y, anchors.cockpit.z});
    const Vec3 b = engine.point({anchors.engine.x * side, anchors.engine.y, anchors.engine.z * engineLevel});
    Vec3 forward = a - b;
    const float distance = length(forward);
    // Retail leaves a short vector unchanged, and does not normalize the two
    // cross products. In particular, near-vertical cables narrow naturally.
    if (distance >= .0001f)
        forward = {forward.x / distance, forward.y / distance, forward.z / distance};
    const Vec3 right = cross(forward, {0, 0, 1});
    const Vec3 up = cross(right, forward);
    Mat4 result = Mat4::translation(a);
    const Vec3 basis[] = {right * .004f, forward * (distance * .01f), up * .004f};
    for (unsigned i = 0; i < 3; ++i) {
        result.m[i * 4] = basis[i].x;
        result.m[i * 4 + 1] = basis[i].y;
        result.m[i * 4 + 2] = basis[i].z;
    }
    return result;
}
PodModelIds readPodModelIds(const std::string &executable, unsigned index) {
    if (index >= 23)
        throw std::runtime_error("Pod index out of range");
    uint32_t words[5];
    readOriginalWords(executable, 0x4c2700 + index * 0x34, words, 5);
    if (words[0] != index || words[1] > 4095 || words[2] > 4095 || words[3] > 4095 || words[4] > 4095)
        throw std::runtime_error("Unsupported original pod model table");
    return {words[1], words[2], words[3], words[4]};
}
std::string readPodName(const std::string &executable, unsigned index) {
    if (index >= 23)
        throw std::runtime_error("Pod index out of range");
    uint32_t pointers[2];
    readOriginalWords(executable, 0x4c2700 + index * 0x34 + 0x14, pointers, 2);
    const auto b = Bytes::read(executable);
    std::string result;
    for (uint32_t pointer : pointers) {
        if (!pointer)
            continue;
        if (pointer > UINT32_MAX - 128)
            throw std::runtime_error("Invalid pilot name pointer");
        std::string part;
        bool terminated = false;
        for (unsigned i = 0; i < 128; ++i) {
            unsigned ch = b.u8(originalFileOffset(b, pointer + i, 1));
            if (!ch) {
                terminated = true;
                break;
            }
            if (ch < 32 || ch > 126)
                throw std::runtime_error("Invalid original pilot name");
            part += char(ch);
        }
        if (!terminated)
            throw std::runtime_error("Unterminated original pilot name");
        // Retail embeds /SCREENTEXT_number/ followed by ~~ and the fallback name.
        if (part.compare(0, 12, "/SCREENTEXT_") == 0) {
            const auto end = part.find('/', 1);
            if (end == std::string::npos)
                throw std::runtime_error("Invalid pilot name localization token");
            part.erase(0, end + 1);
        }
        if (part.compare(0, 2, "~~") == 0)
            part.erase(0, 2);
        if (part.empty())
            continue;
        if (part.find('/') != std::string::npos || part.find('~') != std::string::npos)
            throw std::runtime_error("Unsupported pilot name markup");
        if (!result.empty())
            result += ' ';
        result += part;
    }
    if (result.empty() || result.size() > 64)
        throw std::runtime_error("Missing original pilot name");
    return result;
}
std::array<Vec3, 5> readPodAssemblyOffsets(const std::string &executable, unsigned index) {
    const auto offsets = readPodVisualOffsets(executable, index);
    // PoddAnimateEngines (0x470ae0) uses the body transform for Neva Kee;
    // PoddUpdate (0x470610) then copies that cockpit transform to both engines.
    if (index == 14)
        return {};
    const Vec3 right = offsets.rightEngine, left{-right.x, right.y, right.z};
    std::array<Vec3, 5> result{right, left, offsets.cockpit, right, left};
    if (index == 19) {
        // The four-engine branch adds the shared original offset to the primary
        // positions, mirroring only X for the left pair (0x470ae0).
        float delta[3];
        readOriginalFloats(executable, 0x4c7a40, delta, 3);
        for (float value : delta)
            if (std::abs(value) > 1000)
                throw std::runtime_error("Unsupported secondary engine offset");
        result[3] = right + Vec3{delta[0], delta[1], delta[2]};
        result[4] = left + Vec3{-delta[0], delta[1], delta[2]};
    }
    return result;
}
FrontendRacerProfile readFrontendRacerProfile(const std::string &executable,unsigned pilot) {
    if(pilot>=23)throw std::runtime_error("Invalid preview pilot");
    FrontendRacerProfile profile;
    readOriginalFloats(executable,0x4c271c+pilot*0x34,&profile.scale,1);
    if(!std::isfinite(profile.scale))throw std::runtime_error("Invalid preview scale");
    if(profile.scale<.3f||profile.scale>5)profile.scale=1;
    const auto visual=readPodVisualOffsets(executable,pilot);
    float secondary[3];readOriginalFloats(executable,0x4c7a40,secondary,3);
    const Vec3 right=visual.rightEngine,left{-right.x,right.y,right.z},delta{secondary[0],secondary[1],secondary[2]};
    profile.offsets={right,left,visual.cockpit,right+delta,left+Vec3{-delta.x,delta.y,delta.z}};
    profile.sharedCockpit=visual.cockpit.y==0;
    profile.secondaryEngines=readPodModelIds(executable,pilot).detailed==40;
    uint32_t height;readOriginalWords(executable,0x4c2724+52*pilot,&height,1);
    profile.garageHeight=int8_t(height&255)*10.f;
    return profile;
}
FrontendGaragePilotProfile readFrontendGaragePilotProfile(const std::string &executable,unsigned pilot) {
    if(pilot>=23)throw std::runtime_error("Invalid garage pilot");
    float v[6],height;readOriginalFloats(executable,0x4c43d0,v,6);readOriginalFloats(executable,0x4c2720+pilot*52,&height,1);
    const auto camera=readFrontendCameras(executable)[20];
    FrontendGaragePilotProfile p;p.position={v[0],v[1],-157};p.target={v[3],v[4],v[5]};
    p.heading=frontendDroidHeading(p.position.x-p.target.x,p.target.y-p.position.y);
    p.targetHeading=frontendDroidHeading(p.target.x-camera.target.x,camera.target.y-p.target.y);
    p.focusHeight=float(double(height)*.6667-157.);
    return p;
}
FrontendPilotProfile readFrontendPilotProfile(const std::string &executable,unsigned pilot) {
    if(pilot>=23)throw std::runtime_error("Invalid standing pilot");
    FrontendPilotProfile out;readOriginalWords(executable,0x4c2730+52*pilot,&out.model,1);
    uint32_t timing;readOriginalWords(executable,0x4c2620+13*4,&timing,1);
    float rate;readOriginalFloats(executable,0x4ad664,&rate,1);
    out.start=int16_t(timing&65535)*rate;out.end=int16_t(timing>>16)*rate;
    float position[3];readOriginalFloats(executable,0x4c4490,position,3);out.finalPosition={position[0],position[1],position[2]};
    if(out.model>=323||out.start<0||out.end<=out.start||out.end>120)throw std::runtime_error("Invalid standing pilot metadata");
    return out;
}
std::array<FrontendActorProfile,14> readShopPilotClips(const std::string &executable,unsigned pilot) {
    const auto puppet=readFrontendPilotProfile(executable,pilot);uint32_t timing[14];float rate;
    readOriginalWords(executable,0x4c2620,timing,14);readOriginalFloats(executable,0x4ad664,&rate,1);
    std::array<FrontendActorProfile,14> out;
    for(unsigned i=0;i<out.size();++i) {
        auto &p=out[i];p.model=puppet.model;p.scale=.3f;p.position={-20,-100,-60};p.heading=frontendDroidHeading(-20,100);
        p.start=int16_t(timing[i]&65535)*rate;p.end=int16_t(timing[i]>>16)*rate;p.transition=p.loopTransition=.2f;
        if(p.start<0||p.end<=p.start||p.end>120)throw std::runtime_error("Invalid shop pilot clip");
    }
    return out;
}
CourseRaceInfo readCourseRaceInfo(const std::string &executable, unsigned model, unsigned spline) {
    uint32_t words[75];
    readOriginalWords(executable, 0x4bfee8, words, 75);
    for (unsigned i = 0; i < 25; ++i) {
        auto *row = words + i * 3;
        if (row[0] != model || row[1] != spline)
            continue;
        CourseRaceInfo result{model, spline, (row[2] >> 8) & 255, row[2] & 255, (row[2] >> 16) & 255,i};
        if (result.planet >= 8 || result.track >= 4 || result.favorite >= 23)
            throw std::runtime_error("Unsupported original course metadata");
        return result;
    }
    throw std::runtime_error("Course assets not found in original race table");
}
PodVisualOffsets readPodVisualOffsets(const std::string &executable, unsigned index) {
    if (index >= 23)
        throw std::runtime_error("Pod index out of range");
    // First two vectors in the original 0x6c-byte visual table row, used by
    // swrModel_PoddAnimateEngines (0x470ae0). Left engine mirrors the second X.
    float values[6];
    readOriginalFloats(executable, 0x4c7088 + index * 0x6c, values, 6);
    for (float value : values)
        if (std::abs(value) > 1000)
            throw std::runtime_error("Unsupported pod visual offsets");
    return {{values[0], values[1], values[2]}, {values[3], values[4], values[5]}};
}
PodStats readPodStats(const std::string &executable, unsigned index) {
    if (index >= 23)
        throw std::runtime_error("Pod index out of range");
    float values[15];
    readOriginalFloats(executable, 0x4c2bb0 + index * 60, values, 15);
    static_assert(sizeof(PodStats) == sizeof(values));
    PodStats result;
    std::memcpy(&result, values, sizeof(result));
    if (result.acceleration <= 0 || result.maxSpeed <= 0 || result.airBrakeInv <= 0 ||
        result.decelerationInterval <= 0)
        throw std::runtime_error("Unsupported pod parameters");
    return result;
}
PodStats readAiPodStats(const std::string &executable, unsigned index) {
    PodStats base = readPodStats(executable, index), result;
    float values[15];
    readOriginalFloats(executable, 0x4c3114, values, 15);
    std::memcpy(&result, values, sizeof(result));
    // BuildRosterSinglePlayer copies the common AI row, then these three values.
    result.hoverHeight = base.hoverHeight;
    result.bumpMass = base.bumpMass;
    result.intersectRadius = base.intersectRadius;
    if (result.acceleration <= 0 || result.maxSpeed <= 0 || result.airBrakeInv <= 0 ||
        result.decelerationInterval <= 0)
        throw std::runtime_error("Unsupported AI handling parameters");
    return result;
}
// Original VA 0x00480650. Preserve the exact float32 constant.
float originalDecelerator(float deceleration, float dt) {
    return 1.0f - (dt * 33.333336f) / (dt * 33.333336f + deceleration);
}
// Original VA 0x004783e0. The original frame delta is a double, state is float32.
float updateOriginalSpeed(SpeedState &s, const PodStats &p, double dt) {
    float accel = ((s.flags0 & BOOSTING) || (s.flags1 & BOOST_START)) ? 4.f : 1.5f;
    if (s.throttle <= .1f) {
        if (s.throttle >= -.1f) {
            s.accelThrust *= originalDecelerator(
                (s.scoreFlags & 8) || s.accelThrust >= .2f ? p.decelerationInterval : 10.f, float(dt));
        } else {
            float v = float(dt * accel * s.throttle + s.accelThrust);
            bool braking = s.throttle > -.6f;
            s.accelThrust = v;
            if (braking && v < s.throttle * .5f)
                s.accelThrust *= originalDecelerator(20.f, float(dt));
        }
    } else {
        float v = float(dt * accel * s.throttle + s.accelThrust);
        bool below = s.throttle < .99f;
        s.accelThrust = v;
        float ceiling = below ? s.throttle / (1.f - s.throttle) : 10000.f;
        if (ceiling < v)
            s.accelThrust *= originalDecelerator(p.decelerationInterval, float(dt));
    }
    if (s.flags0 & BRAKING)
        s.accelThrust *= originalDecelerator(p.airBrakeInv, float(dt));
    float speed = s.accelThrust <= 0 ? -((-s.accelThrust * p.maxSpeed) / (p.acceleration - s.accelThrust))
                                     : (s.accelThrust * p.maxSpeed) / (p.acceleration + s.accelThrust);
    speed *= s.speedMultiplier;
    if (s.groundDistance >= 15)
        s.flags1 &= ~GROUNDED;
    else {
        uint32_t flags = s.flags1;
        if (!(flags & GROUNDED)) {
            s.flags1 = flags | GROUNDED;
            if (s.surfaceSpeedFactor < 1)
                s.flags1 = flags | GROUNDED | IMMUNITY;
        }
        speed *= s.surfaceSpeedFactor;
    }
    speed += s.surfaceSpeedBonus;
    if ((s.flags0 & ZOFF) && speed < 75)
        speed = 75;
    if ((s.flags0 & AI) && s.pitch < -.5f) {
        if (s.flags1 & FINISHED)
            return speed * 1.9f;
        speed *= 1.3f;
    }
    return speed;
}
// Original VA 0x004787f0. Boost activation/charge window belongs to the control state machine.
float updateOriginalBoost(SpeedState &s, const PodStats &p, double dt) {
    if (!(s.flags0 & BOOSTING)) {
        if (s.boostValue > 0)
            s.boostValue *= originalDecelerator(5.f, float(dt));
        if (s.boostValue < .001f)
            s.boostValue = 0;
    } else
        s.boostValue += float(dt * 1.5);
    if (s.flags0 & BRAKING)
        s.flags0 &= ~BOOSTING;
    return s.boostValue > 0 ? (s.boostValue * p.boostThrust) / (s.boostValue + .33f) : 0;
}
// Original VA 0x00478a70. All vectors remain in original game coordinates/units.
Vec3 applyOriginalTraction(TractionState &s, const PodStats &p, float speed, Vec3 forward, double dt) {
    Vec3 direction = speed <= 0 ? forward * -1.f : forward;
    float opposing = dot(direction, s.velocity);
    if (opposing < 0)
        s.velocity = s.velocity + direction * -opposing;
    Vec3 desired = forward * speed;
    float grip = p.antiSkid * s.surfaceGripFactor * s.slide;
    float traction = (1.f - grip * grip) * .99666601f;
    if (s.paceMultiplier > 1)
        traction = s.paceMultiplier <= 2 ? (2.f - s.paceMultiplier) * traction : 0;
    traction = keepOriginalFrame(traction, dt, s.referenceRate);
    float step = float(dt), keep = 1.f - traction;
    auto blend = [&](float target, float prior) {
        return (1.f / step) * (target * step * keep + step * prior * traction);
    };
    s.velocity = {blend(desired.x, s.velocity.x), blend(desired.y, s.velocity.y),
                  blend(desired.z, s.velocity.z)};
    Vec3 result = s.velocity;
    float len = length(result);
    // Preserve the original normalizer's very-small-vector behaviour.
    if (len >= .0001f)
        result = result * (1.f / len);
    result = result * std::abs(speed);
    if (!(s.flags1 & 0x10)) {
        float target = (s.flags1 & 4) ? .8f : 1.f;
        if (s.flags1 & 8)
            target *= .45f;
        if (s.slide < target)
            s.slide = std::min(target, float(s.slide + dt * 2));
        else if (s.slide > target)
            s.slide = std::max(target, float(s.slide - (dt + dt)));
    }
    return result;
}
// Original VA 0x00478d80. Terrain raycasting is supplied by the caller.
Vec3 integrateOriginalMotion(MotionState &s, const PodStats &p, Vec3 position, Vec3 forward, double dt,
                             const TrackContact &contact) {
    float speed = updateOriginalSpeed(s.speed, p, dt);
    speed += updateOriginalBoost(s.speed, p, dt);
    s.traction.flags1 = s.speed.flags1;
    Vec3 velocity = applyOriginalTraction(s.traction, p, speed, forward, dt);
    if (!(s.speed.flags1 & 0x400) && !(s.speed.flags0 & 0x2000000) && velocity.z > 0) {
        float horizontal = velocity.y * velocity.y + velocity.x * velocity.x;
        if (horizontal * .13690001f < velocity.z * velocity.z)
            velocity.z = std::sqrt(horizontal) * .2f;
    }
    velocity = velocity + s.opponentVelocity;
    float decay = originalDecelerator(4, float(dt));
    s.collisionVelocity = s.collisionVelocity * decay;
    s.opponentVelocity = s.opponentVelocity * decay;
    if (!(s.speed.flags0 & (0x1000 | 0x4000)) &&
        (s.speed.throttle > .1f || -s.speed.throttle > .1f || !(s.speed.flags0 & 0x2000))) {
        float projection = dot(velocity, s.slopeVelocity);
        float len = length(s.slopeVelocity);
        if (projection < 0 || len <= 1)
            velocity = velocity + s.slopeVelocity;
        else {
            if (speed > 1) {
                float ratio = projection / (speed * 60);
                if (ratio > 0) {
                    float delta = float(dt * ratio);
                    s.speed.accelThrust += delta + delta;
                }
            }
            float factor = std::max(1.f, (projection / len) * .01f);
            velocity = velocity + s.slopeVelocity * factor;
        }
    }
    Vec3 result = position + velocity * float(dt);
    if (((float(s.lodDistance) - 400) * .0016666667f >= 1 && !(s.speed.flags0 & 0x20) &&
         !(s.speed.flags1 & 0x4000000)) ||
        (s.speed.flags1 & 0x800000)) {
        s.wallPushback = {};
        return result;
    }
    Vec3 saved = result;
    int iterations = 0;
    bool hit = contact && contact(result, position);
    for (; hit && iterations < 6; iterations++)
        hit = contact(result, position);
    if (iterations > 0 && (s.speed.flags0 & AI))
        s.speed.accelThrust *= originalDecelerator(5, float(dt));
    s.wallPushback = result - saved;
    return result;
}
} // namespace rq
