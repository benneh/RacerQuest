// SPDX-License-Identifier: AGPL-3.0-or-later
#include "shop_audio.hpp"
#pragma clang fp contract(off)
namespace rq {
void originalShopGreeting(uint32_t &flags,int area,const ShopVoiceDispatch &say) {
    // 0x437ea0 and the greeting branch of 0x43abc0.
    if((flags&0x30)!=0x30||area<0||area>2)return;
    flags&=~0x20u;
    const uint32_t visited=area==0?2u:area==1?8u:4u;
    if(!(flags&visited)) {
        flags|=visited;say({2,0,false,{area==0?1:area==1?15:53,0,0,0,0}});
    }else if(area==0)say({2,0,true,{22,23,30,31,56}});
    else if(area==1)say({2,0,true,{41,46,47,48,12}});
    else say({2,0,true,{31,37,47,51,55}});
}
void originalShopPilotIdleVoice(unsigned pilot,uint32_t flags,int screen,OriginalRandom &random,const ShopVoiceDispatch &say) {
    // Elmo state 0x11. Race-staging screen 8 has a separate dialogue branch.
    if((flags&0x80000000u)||(screen!=4&&screen!=7))return;
    auto unit=[&](){return float(random.next())*4.656612873077393e-10f;};
    if(unit()>=.15f)return;
    say({0,int(pilot),true,unit()>.998f?std::array<int,5>{6,9,6,9,6}:std::array<int,5>{1,5,18,14,8}});
}
int originalShopTradeVoice(bool accepted,unsigned pilot,uint32_t flags,OriginalRandom &random,
                          const ShopVoiceDispatch &say,int wattoState) {
    // Elmo states 0x19/0x1a, followed by hovering Watto's 0x23/0x24.
    auto watto=[&](std::array<int,5> lines){if((flags&0x30)==0x10)say({2,0,true,lines});};
    if(float(random.next())*4.656612873077393e-10f>=.75f)
        say({0,int(pilot),true,accepted?std::array<int,5>{2,2,2,2,2}:std::array<int,5>{3,3,3,5,5}});
    else watto(accepted?std::array<int,5>{10,11,12,13,18}:std::array<int,5>{2,31,7,8,9});
    if(wattoState!=0x1d&&wattoState!=0x20)return wattoState;
    if(float(random.next())*4.656612873077393e-10f<.25f)
        watto(accepted?std::array<int,5>{11,12,13,45,20}:std::array<int,5>{18,40,54,14,23});
    return (accepted?0x23:0x24)+(wattoState==0x20?2:0);
}
void ShopVoiceController::bind(std::shared_ptr<const RaceVoiceAssets> resources) {
    assets=std::move(resources);state={};playback={};area=-1;flags&=~0x30u;
    if(assets)playback.durationMilliseconds=assets->durationMilliseconds;
}
void ShopVoiceController::dispatch(const ShopVoiceCue &cue,const std::array<int,16> &playing,SoundEvents &out,OriginalRandom *source) {
    if(!assets)return;
    playback.live={};unsigned slot=0;
    for(int line:cue.lines) {
        const int id=assets->catalog.resolve(cue.category,cue.variant,line);
        if(id>=0&&std::find(playing.begin(),playing.end(),id)!=playing.end())playback.live[slot++]={id,1};
    }
    std::optional<VoiceEvent> event;
    if(cue.random)randomOriginalVoice(state,assets->catalog,playback,cue.category,cue.variant,cue.lines,source?*source:random,event);
    else event=playOriginalVoice(state,assets->catalog,playback,cue.category,cue.variant,cue.lines[0]);
    if(event)out.emit(event->request);
}
SoundEvents ShopVoiceController::advance(double dt,int nextArea,bool audible,const std::array<int,16> &playing) {
    SoundEvents out;
    if(nextArea!=area) {area=nextArea;flags&=~0x30u;if(area>=0)flags|=0x20;}
    if(audible)flags|=0x10;else flags&=~0x10u;
    if(!assets)return out;
    updateOriginalDelayedVoice(state,assets->catalog,playback,0,std::max(0.,dt));
    originalShopGreeting(flags,area,[&](const auto &cue){dispatch(cue,playing,out);});
    return out;
}
SoundEvents ShopVoiceController::trade(bool accepted,unsigned pilot,const std::array<int,16> &playing,int wattoState) {
    SoundEvents out;
    if((area!=0&&area!=2)||!assets)return out;
    originalShopTradeVoice(accepted,pilot,flags,random,[&](const auto &cue){dispatch(cue,playing,out);},wattoState);
    return out;
}
SoundEvents ShopVoiceController::ambient(const std::array<int,5> &lines,OriginalRandom &random,const std::array<int,16> &playing) {
    SoundEvents out;
    if((flags&0x30)==0x10&&area>=0&&area<=2)dispatch({2,0,true,lines},playing,out,&random);
    return out;
}
SoundEvents ShopVoiceController::pilotIdle(unsigned pilot,OriginalRandom &random,const std::array<int,16> &playing) {
    SoundEvents out;
    if(!assets||(flags&0x30)!=0x10||area<0||area>2)return out;
    originalShopPilotIdleVoice(pilot,flags,area==2?4:7,random,[&](const auto &cue){dispatch(cue,playing,out,&random);});
    return out;
}
} // namespace rq
