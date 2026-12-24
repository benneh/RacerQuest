// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "flame_attack.hpp"
namespace rq {
struct RaceTauntPlan {
    bool fired=false;
    FlameAttackSpawn flame;
    std::array<int,5> candidates{};
};
// Retail player-taunt dispatch,with an already gathered input request. Original
// flame calculation precedes the voice-branch RNG. The caller allocates its
// returned smoke request and emits these voice candidates through the bank.
RaceTauntPlan originalRaceTaunt(uint32_t flags0,uint32_t flags1,unsigned pilot,bool requested,
    bool hasFlame,float &flameTimer,Vec3 position,OriginalRandom &);
} // namespace rq
