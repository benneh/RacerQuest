// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_taunt.hpp"
namespace rq {
#pragma clang fp contract(off)
bool originalFrontendTauntRequested(bool tournament,unsigned local,unsigned favourite,float modifier,bool blocked) {
    // MainMenu (0x4368a0): the held input is required, not a menu preference.
    return tournament&&local<23&&favourite<23&&local!=favourite&&!std::isnan(modifier)&&modifier!=0&&!blocked;
}
std::array<FrontendTauntPilotEntry,2> frontendTauntPilotEntries() {
    // SetupScreenScene (0x459150), screen15, slots28/29.
    return {{{28,20,{200,-300,-157},{200,-300,-157},180,180},
             {29,20,{200,-500,-157},{200,-500,-157},0,0}}};
}
FrontendTauntFrame FrontendTauntState::advance(const FrontendTauntMetadata &meta,unsigned local,unsigned rival,
        float dt,bool accept,bool cancel,bool visible) {
    if(local>=23||rival>=23||!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid taunt frame");
    FrontendTauntFrame frame;if(!visible)return frame;
    if(!started){started=true;camera={{296,-206,-68},{0,-680,-68}};}
    frame.sounds.emit({27,7,.05f,.8f,true});
    if(remaining>=0) {
        const double next=double(remaining)-double(dt)*meta.rate;
        remaining=float(next);if(next<=0)done=true;
    }
    podPositions={Vec3{0,local==7?200.f:local==17?400.f:0.f,50},Vec3{0,meta.podSpacing,50}};
    if(accept||cancel){remaining=0;done=true;}
    if(remaining<meta.rivalUpper&&remaining>meta.rivalLower) {
        frame.captions[0]=true;
        if(!rivalSpoken){rivalSpoken=true;frame.animationState[1]=24;frame.sounds.emit({183+int(rival),7,.25f,1,false});}
    }
    if(remaining<meta.playerUpper&&remaining>meta.playerLower) {
        frame.captions[1]=true;
        if(!playerSpoken) {
            playerSpoken=true;frame.animationState[0]=24;camera={{315,-566,-70},{-315,365,-82}};
            frame.sounds.emit({183+int(local),7,.25f,1,false});
        }
    }
    return frame;
}
}
