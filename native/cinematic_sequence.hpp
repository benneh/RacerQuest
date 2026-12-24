// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "original_audio_tables.hpp"
#include <cctype>
namespace rq {
struct CinematicCatalog {
    std::array<std::string,11> names; // Eight planets, then the three opening films.
    bool ready()const{return !names[0].empty();}
};
inline bool cinematicAudienceReady(bool presenceSupported,bool presenceKnown,bool userPresent) {
    // Runtimes without the extension retain the prior always-present policy.
    // Supporting runtimes send the initial state when the session begins.
    return !presenceSupported||(presenceKnown&&userPresent);
}
inline CinematicCatalog readCinematicCatalog(const std::string &executable){
    AudioTables table(executable);CinematicCatalog result;
    for(unsigned i=0;i<result.names.size();++i){
        auto name=table.text(table.u32(0x4b7a08+i*4),32,true);
        std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
        if(name.size()<5 || name.substr(name.size()-4)!=".znm" || name.find('.')!=name.size()-4)
            throw std::runtime_error("Invalid original cinematic filename");
        result.names[i]=std::move(name);
    }
    return result;
}
// Retail opening order (0x423580), planet selection (0x457410). Visited films
// are session state: retail load/profile entry clears the active seen mask.
class CinematicSequence {
    std::array<unsigned,3> clips{};
    unsigned cursor=0,count=0;
    uint8_t seen=0;
    int profile=-2;
    bool openingPending=true,race=false;
public:
    bool active()const{return cursor<count;}
    bool returnsToRace()const{return race;}
    unsigned current()const{if(!active())throw std::runtime_error("No active cinematic");return clips[cursor];}
    unsigned ordinal()const{return cursor+1;}
    unsigned size()const{return count;}
    bool opening(bool replay=false){
        if(active() || (!replay && !openingPending))return false;
        openingPending=false;race=false;clips={8,9,10};cursor=0;count=3;return true;
    }
    bool beforeRace(unsigned planet,int profileKey){
        if(active() || planet>=8)return false;
        if(profile!=profileKey){profile=profileKey;seen=0;}
        if(seen&(1u<<planet))return false;
        race=true;clips[0]=planet;cursor=0;count=1;return true;
    }
    void advance(bool available=true){
        if(!active())return;
        if(race && available)seen|=uint8_t(1u<<current());
        ++cursor;
    }
    void skipAll(){while(active())advance();}
};
}
