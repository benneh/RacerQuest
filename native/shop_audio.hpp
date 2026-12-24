// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "race_voice.hpp"
namespace rq {
struct ShopVoiceCue {
    int category=2,variant=0;
    bool random=false;
    std::array<int,5> lines{};
};
using ShopVoiceDispatch=std::function<void(const ShopVoiceCue &)>;
// Areas: 0 parts, 1 pit droids, 2 junkyard. Flags retain the retail visit bits.
void originalShopGreeting(uint32_t &flags,int area,const ShopVoiceDispatch &);
// Pilot standing-idle entry in parts/droids or junkyard (retail screens 7/4).
void originalShopPilotIdleVoice(unsigned pilot,uint32_t flags,int screen,OriginalRandom &,const ShopVoiceDispatch &);
// Returns the hovering Watto reaction state; caller supplies the sound backend.
int originalShopTradeVoice(bool accepted,unsigned pilot,uint32_t flags,OriginalRandom &,
                          const ShopVoiceDispatch &,int wattoState=0x1d);
class ShopVoiceController {
    std::shared_ptr<const RaceVoiceAssets> assets;
    VoiceState state;
    VoicePlayback playback;
    OriginalRandom random;
    uint32_t flags=0;
    int area=-1;
    void dispatch(const ShopVoiceCue &,const std::array<int,16> &,SoundEvents &,OriginalRandom *source=nullptr);
  public:
    void bind(std::shared_ptr<const RaceVoiceAssets>);
    SoundEvents advance(double dt,int nextArea,bool audible,const std::array<int,16> &playing);
    SoundEvents trade(bool accepted,unsigned pilot,const std::array<int,16> &playing,int wattoState=0x1d);
    SoundEvents ambient(const std::array<int,5> &,OriginalRandom &,const std::array<int,16> &playing);
    SoundEvents pilotIdle(unsigned pilot,OriginalRandom &,const std::array<int,16> &playing);
};
} // namespace rq
