// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
namespace rq {
struct FrontendRacerRoute {
    int screen=9,player=0,profile=0;
    bool fade=false,save=false;
};
// SelectVehicle's post-confirmation/cancellation dispatch; animation and writes
// preceding this decision are separate from the destination calculation.
FrontendRacerRoute originalFrontendRacerRoute(int previous,int player,int players,int profile,bool exists,bool cancel);
}
