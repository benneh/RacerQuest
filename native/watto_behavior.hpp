// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend.hpp"
#include "physics.hpp"
namespace rq {
struct WattoBehavior {
    int state=0x1d;
    Vec3 position,target;
    float heading=0,targetHeading=0,elapsed=0,delay=0;
    bool reached=false;
};
using WattoRoute=std::array<Vec3,3>; // Original waypoints 3 (seat), 4 (counter), 5 (junkyard).
WattoRoute readWattoRoute(const std::string &executable);
std::array<FrontendActorProfile,11> readWattoProfiles(const std::string &executable);
float originalWattoEntry(int state,unsigned pilot,OriginalRandom &,const OriginalSpeechDispatch &);
// Advances one F0 dispatch, returning the requested state without running its entry action.
void advanceWattoBehavior(WattoBehavior &,const WattoRoute &,float clipTime,float clipEnd,float dt,OriginalRandom &,Vec3 player={});
}
