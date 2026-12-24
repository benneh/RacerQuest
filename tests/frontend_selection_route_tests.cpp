// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_selection_route.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc,char **argv) {
    try {
        if(argc!=2)throw std::runtime_error("frontend_selection_route_tests fixture");
        std::ifstream file(argv[1]);int previous,player,players,profile,exists,cancel,page,nextPlayer,nextProfile,fade,save;unsigned count=0,mask=0;
        while(file>>previous>>player>>players>>profile>>exists>>cancel>>page>>nextPlayer>>nextProfile>>fade>>save) {
            const auto route=originalFrontendRacerRoute(previous,player,players,profile,exists,cancel);
            if(route.screen!=page||route.player!=nextPlayer||route.profile!=nextProfile||route.fade!=bool(fade)||route.save!=bool(save))throw std::runtime_error("Original racer destination differs");
            mask|=1u<<page;++count;
        }
        if(count!=960||mask!=((1u<<1)|(1u<<2)|(1u<<3)|(1u<<9)|(1u<<12)))throw std::runtime_error("Incomplete racer route coverage");
        std::cout<<"PASS960owned racer routes: initial/main-menu entry,accept/cancel,new/existing profiles,1..4players; destinations,player/profile index,fade and save dispatch\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
