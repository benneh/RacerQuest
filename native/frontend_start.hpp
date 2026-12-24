// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend_profile.hpp"
namespace rq {
struct FrontendStartLabels {
    std::vector<FrontendProfileWidget> widgets;
    std::array<std::string,2> profileHeadings;
    std::string quitPrompt,noNetworkTitle,noNetworkMessage,noNetworkOk;
};
FrontendStartLabels readFrontendStartLabels(const std::string &executable);
struct FrontendDialogLayout {
    std::array<int,4> rect{},messageRect{},contentRect{};
    std::array<int,2> titlePoint{};
    std::vector<FrontendProfileWidget> buttons;
    std::vector<std::string> lines;
    std::vector<std::array<int,2>> linePoints;
};
FrontendDialogLayout frontendDialogLayout(const FrontendFonts &,const std::string &title,
    const std::string &message,const std::vector<std::string> &buttons);
FrontendProfilePanel renderFrontendDialogPanel(const FrontendProfileAssets &,const std::string &title,
    const std::string &message,const std::vector<std::string> &buttons,unsigned selected,int pressed=-1);
struct FrontendDialogEvent {
    bool completed=false,handled=false,navigate=false;
    unsigned result=0xffffffffu;
};
unsigned frontendDialogInitialFocus(unsigned buttons);
FrontendDialogEvent frontendDialogEvent(unsigned event,unsigned argument,bool navigationBlocked=false);
struct FrontendStartRequest {
    int page=-1,dialog=0;
    bool refreshProfiles=false,profileHeading=false,clearMultiplayer=false,quit=false,clearInput=false,handled=false;
};
struct FrontendStartState {
    unsigned pendingDialog=0;bool tournament=false;
    FrontendStartRequest advance(unsigned event,unsigned argument,bool multiplayerAvailable);
};
// Main controller's six normal controls and26team credits. The two logo
// marks have their separate, already-recovered splash-timeline visibility.
std::array<bool,32> frontendStartVisibility(bool alternate);
// Source640x480composition for review/cached layers. Live logo animation must
// draw separate GPU layers, not run this CPU compositor on every VR frame.
FrontendProfilePanel renderFrontendStartPanel(const FrontendProfileAssets &,const FrontendStartLabels &,
    const FrontendTitleFrame &,unsigned selected,bool alternate=false,unsigned layer=0,int pressed=-1);
}
