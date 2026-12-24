// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend_font.hpp"
#include "frontend_title.hpp"
namespace rq {
struct FrontendMenuTheme {
    struct Image {unsigned id;Texture texture;};
    std::vector<Image> images;
    const Texture &image(unsigned id) const;
};
FrontendMenuTheme loadFrontendMenuTheme(const std::string &imagesDirectory);
struct FrontendWidgetSprite {
    unsigned slot=0,image=0;std::array<int,4> rect{};unsigned mode=1,flags=0;
    std::array<uint8_t,4> colour{255,255,255,255};int dx=0,dy=0;
};
// Inclusive original640x480 widget rectangles, before renderer scaling.
std::vector<FrontendWidgetSprite> frontendPanelFrame(const FrontendMenuTheme &,
    std::array<int,4> rect,bool entry,bool selected,unsigned screenWidth=640);
std::vector<FrontendWidgetSprite> frontendButtonFrame(const FrontendMenuTheme &,
    std::array<int,4> rect,unsigned flags,bool selected);
struct FrontendProfileLabels {std::string create,remove,current,back,ok,currentFormat,removePrompt,yes,no,none;};
FrontendProfileLabels readFrontendProfileLabels(const std::string &executable);
struct FrontendProfileWidget {
    enum class Kind {List,Entry,Label,Button};
    Kind kind;unsigned id;int font=0;std::array<int,4> rect{};unsigned flags=0;
    std::string text;
};
std::vector<FrontendProfileWidget> frontendProfileLayout(const FrontendFonts &,
    const FrontendMenuTheme &,const FrontendProfileLabels &);
// Compose recovered sprite geometry on a640x480 design canvas. Text, roster
// scrolling, focus animation, input and page transitions are separate layers.
Texture renderFrontendWidgetArtwork(const FrontendMenuTheme &,
    const std::vector<FrontendWidgetSprite> &,unsigned scale=2);
int frontendWidgetTextHeight(const FrontendFont &,const std::string &);
struct FrontendProfileAssets {
    FrontendMenuTheme theme;FrontendTitleArtwork title;FrontendFonts fonts;FrontendProfileLabels labels;
};
FrontendProfileAssets loadFrontendProfileAssets(const std::string &directory,const std::string &executable);
struct FrontendProfileEntry {uint64_t id;std::string name;};
struct FrontendProfileNameEntry {std::string draft,character;};
struct FrontendProfileNameGeometry {int textX=0,textY=0;std::array<int,4> caret{};}; // Caret x,y,width,height in640x480.
FrontendProfileNameGeometry frontendProfileNameGeometry(const FrontendFonts &,const std::string &,std::array<int,4>);
struct FrontendProfileView {
    std::vector<FrontendProfileEntry> entries;uint64_t active=0;
    unsigned selected=0,first=0;bool pending=false;std::string status;
    std::optional<std::string> removeName;
    std::optional<FrontendProfileNameEntry> nameEntry;
    int pressed=-1; // Action ID; focus remains selected while its frame is pressed.
};
// Original vertical roster control (style0x10000), without a percentage thumb.
std::vector<FrontendWidgetSprite> frontendProfileScroll(const FrontendMenuTheme &,int x,int y,int length,bool selected);
unsigned frontendProfileScrollStep(unsigned count,unsigned first,int direction);
bool frontendProfileScrollVisible(const FrontendFonts &,const FrontendProfileView &);
struct FrontendProfilePanel {
    Texture texture,highlight;
    std::vector<std::array<int,4>> hitRects;
    std::vector<int> actions;
    std::optional<std::array<int,4>> caret;
};
FrontendProfilePanel renderFrontendProfilePanel(const FrontendProfileAssets &,const FrontendProfileView &);
}
