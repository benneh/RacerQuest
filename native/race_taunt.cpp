// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_taunt.hpp"
#pragma clang fp contract(off)
namespace rq {
RaceTauntPlan originalRaceTaunt(uint32_t flags0,uint32_t flags1,unsigned pilot,bool requested,
    bool hasFlame,float &flameTimer,Vec3 position,OriginalRandom &random) {
    RaceTauntPlan result;
    if(!requested||(flags0&15)!=2||(flags0&0x5800)||(flags1&0x4000))return result;
    result.fired=true;
    if(pilot==2)result.flame=originalFlameAttackSpawn(flags0,hasFlame,flameTimer,position,random);
    if(double(random.next())*double(4.656612873077393e-10f)>=.5)
        result.candidates={21,22,23,24,25};
    else result.candidates=pilot==14?std::array<int,5>{3,18,18,19,20}:std::array<int,5>{3,17,18,19,20};
    return result;
}
} // namespace rq
