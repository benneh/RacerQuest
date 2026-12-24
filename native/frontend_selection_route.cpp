// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_selection_route.hpp"
#include <stdexcept>
namespace rq {
FrontendRacerRoute originalFrontendRacerRoute(int previous,int player,int players,int profile,bool exists,bool cancel) {
    if(player<0||players<1||players>4||player>=players||profile<0||profile>5)throw std::runtime_error("Invalid original racer route");
    FrontendRacerRoute route;route.player=player;route.profile=profile;
    if(previous==3){route.screen=3;return route;}
    if(cancel) {
        if(player==0){route.screen=1;route.profile=0;route.fade=route.save=true;}
        else {route.screen=9;--route.player;}
    }else if(profile<4&&!exists)route.screen=2;
    else if(player>=players-1)route.screen=12;
    else {route.screen=9;++route.player;}
    return route;
}
}
