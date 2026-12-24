// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend.hpp"
#include "sound_events.hpp"
#include "frontend_font.hpp"
namespace rq {
bool originalFrontendTauntRequested(bool tournament,unsigned local,unsigned favourite,float modifier,bool blocked);
struct FrontendTauntPilotEntry {
    unsigned slot=28;
    int state=20;
    Vec3 position,target;
    float heading=0,targetHeading=0;
};
std::array<FrontendTauntPilotEntry,2> frontendTauntPilotEntries();
std::array<std::string,23> readFrontendTauntLines(const std::string &executable);
struct FrontendTauntGlyph {
    unsigned font=4;
    int x=0,y=0,offsetX=0,offsetY=0,page=0,u=0,v=0,width=0,height=0,flags=0;
    std::array<uint8_t,4> colour{};
};
std::vector<FrontendTauntGlyph> frontendTauntGlyphs(const FrontendFonts &,const std::string &,bool rival);
struct FrontendTauntCaption {Texture texture;int x=0,y=0;};
FrontendTauntCaption renderFrontendTauntCaption(const FrontendFonts &,const std::vector<FrontendTauntGlyph> &);
struct FrontendTauntMetadata {
    float rate=0,rivalUpper=0,rivalLower=0,playerUpper=0,playerLower=0,podSpacing=0;
};
FrontendTauntMetadata readFrontendTauntMetadata(const std::string &executable);
struct FrontendTauntFrame {
    SoundEvents sounds;
    std::array<int,2> animationState{{-1,-1}}; // Local slot28, rival slot29.
    std::array<bool,2> captions{}; // Rival, then local, in original draw order.
};
struct FrontendTauntState {
    float remaining=5;
    bool started=false,rivalSpoken=false,playerSpoken=false,done=false;
    FrontendCamera camera;
    std::array<Vec3,2> podPositions;
    FrontendTauntFrame advance(const FrontendTauntMetadata &,unsigned localPilot,unsigned rivalPilot,
        float dt,bool accept=false,bool cancel=false,bool visible=true);
};
}
