// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_attract.hpp"
#include "original_audio_tables.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
FrontendAttractRules readFrontendAttractRules(const std::string &executable) {
    AudioTables table(executable);FrontendAttractRules rules;
    rules.randomScale=table.f32(0x4acfa8);
    if(table.f32(0x4ad1cc)!=25.f || rules.randomScale!=4.656612873077393e-10)
        throw std::runtime_error("Unsupported original attract random tables");
    for(unsigned i=0;i<rules.tracks.size();++i) {
        const unsigned at=0x4bfee8+i*12,bytes=table.u32(at+8);
        rules.tracks[i]={int32_t(table.u32(at)),int32_t(table.u32(at+4)),
            bytes&255,(bytes>>8)&255,(bytes>>16)&255,bytes>>24};
    }
    return rules;
}
FrontendAttractPlan planFrontendAttract(const FrontendAttractRules &rules,OriginalRandom &random,
    unsigned laps,bool tournament,bool mirror,unsigned difficultySetting) {
    if(laps<1||laps>5||difficultySetting>4||rules.randomScale!=4.656612873077393e-10)
        throw std::invalid_argument("Invalid original attract configuration");
    bool eligible=false;
    for(unsigned i=0;i<rules.tracks.size();++i) {
        const auto &t=rules.tracks[i];
        if(i==19||t.model==-1||t.track!=0)continue;
        if(t.model<0||t.spline<-1||t.favorite>=23||t.planet>7)
            throw std::invalid_argument("Invalid original attract course table");
        eligible=true;
    }
    if(!eligible)throw std::invalid_argument("No original attract courses");
    auto rng=random;
    for(unsigned attempt=0;attempt<65536;++attempt) {
        const unsigned index=unsigned(double(rng.next())*rules.randomScale*25);
        if(index>=rules.tracks.size())throw std::runtime_error("Invalid original attract pick");
        const auto &selected=rules.tracks[index];
        if(index==19||selected.model==-1||selected.track!=0)continue;
        // StartRace substitutes the original row16 assets for a missing spline.
        const auto &t=selected.spline==-1?rules.tracks[16]:selected;
        if(t.model<0||t.spline<0||t.favorite>=23||t.planet>7)
            throw std::invalid_argument("Invalid original attract fallback");
        FrontendAttractPlan plan;plan.selectedIndex=index;
        plan.course={unsigned(t.model),unsigned(t.spline),t.planet,t.track,selected.favorite,index};
        plan.laps=tournament?3:laps;plan.difficulty=tournament?0:int(difficultySetting)-2;
        plan.mirror=mirror;plan.rosterSeed=rng.state;
        plan.roster=originalSinglePlayerRoster(0,selected.favorite,3,2,rng);
        random=rng;return plan;
    }
    throw std::runtime_error("Original attract selection exceeded bounded retries");
}
bool requestFrontendAttract(float &countdown,int &fade,int &hangRequest) {
    if(fade!=0||!(countdown<=0))return false;
    countdown=30;fade=-1;hangRequest=2;return true;
}
}
