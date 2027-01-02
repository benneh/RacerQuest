// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include "frontend_tower_layout.hpp"
namespace rq {
struct FrontendGlyph {
    int page=-1,flags=0,advance=0,offsetY=0,offsetX=0,u=0,v=0,width=0,height=0;
};
struct FrontendFont {
    unsigned first=0,last=0;
    unsigned lineHeight=0;
    std::vector<Texture> pages;
    std::vector<FrontendGlyph> glyphs;
    const FrontendGlyph *glyph(unsigned char ch) const;
    int width(const std::string &text) const;
};
using FrontendFonts=std::array<FrontendFont,7>;
FrontendFonts readFrontendFonts(const std::string &executable);
struct FrontendTextPanel {Texture texture;std::vector<int> hitRegions;};
// VR panel layout uses original glyphs/advances; it is not the original screen layout.
FrontendTextPanel renderFrontendTextPanel(const FrontendFonts &fonts,const std::string &text,bool hub=false);
struct FrontendMenuTheme;
struct FrontendHorizontalAxisArtwork;
struct FrontendUtilityPanel {Texture texture;std::vector<std::array<int,4>> hitRects;};
FrontendUtilityPanel renderFrontendShopControls(const FrontendFonts &,const std::string &title,
    const FrontendHorizontalAxisArtwork &,bool detail,unsigned selected,const std::string &status);
// Custom VR pages are composed from the retail settings-button artwork and
// fonts.  The pause root keeps the retail in-race menu's centered 320x240
// coordinates and twelve-pixel row spacing, scaled for the VR panel.
FrontendUtilityPanel renderFrontendSettingsPanel(const FrontendFonts &,const FrontendMenuTheme &,
                                                 const std::string &text);
FrontendUtilityPanel renderFrontendPausePanel(const FrontendFonts &,const std::string &text);
// LAN pages: a title, then ". " information lines, "> " or "  " choices and "~ " chat lines.
FrontendUtilityPanel renderFrontendLanPanel(const FrontendFonts &,const std::string &text);
struct FrontendHubLabels;
enum class FrontendHubAction : unsigned;
struct FrontendHubPanel {Texture base,highlight;std::vector<std::array<int,4>> hitRects;};
enum class TowerPanelLayout {Selection,CourseInfo,Hub};
void fitFrontendTowerPanel(FrontendHubPanel &,const TowerMenuCalibration &,TowerPanelLayout layout=TowerPanelLayout::Selection);
FrontendHubPanel renderFrontendHub(const FrontendFonts &,const FrontendHubLabels &,const std::vector<FrontendHubAction> &,unsigned selected,const std::string &footer={});
struct PodStats;
std::array<float,7> frontendStatBars(const PodStats &stats);
struct CareerProfile;
struct FrontendStatComparison {
    std::array<float,7> base{},current{},preview{};int changed=-1;
    bool operator==(const FrontendStatComparison &b) const {return base==b.base&&current==b.current&&preview==b.preview&&changed==b.changed;}
};
FrontendStatComparison frontendUpgradeComparison(const PodStats &,const CareerProfile &,int category=-1,unsigned level=0,unsigned health=255);
struct FrontendStatDraw {unsigned slot,sprite;int x,y;float sx=1,sy=1;std::array<uint8_t,4> colour;};
struct FrontendHorizontalAxis {
    float leftAlpha=0,rightAlpha=0;
    void advance(bool leftAvailable,bool rightAvailable,float dt);
    std::vector<FrontendStatDraw> draws(int baseline,bool leftHeld=false,bool rightHeld=false) const;
};
// Slots170..176; left-side assets include their original horizontal flip.
struct FrontendHorizontalAxisArtwork {std::array<Texture,7> sprites;};
FrontendHorizontalAxisArtwork loadFrontendHorizontalAxis(const std::string &spriteBlock);
// Retail Podracer Selection: centered title/name, the recovered horizontal
// arrow control and its original OK image. Actions are left, right and OK.
FrontendHubPanel renderFrontendRacerSelection(const FrontendFonts &,const FrontendHorizontalAxisArtwork &,
    const FrontendMenuTheme *,const std::string &pilot,int selected,float phase,const std::string &status={},bool towerLayout=false,const TowerMenuCalibration &calibration={});
struct FrontendResultsLabels {
    std::string title,prize;
    std::array<unsigned,23> portraitIds{};
    std::array<std::string,23> names;
};
FrontendResultsLabels readFrontendResultsLabels(const std::string &executable);
struct FrontendResultsArtwork {
    FrontendResultsLabels labels;
    std::array<Texture,23> portraits;
    // Arrow, circle, lit arrow, vertical bar.
    std::array<Texture,4> scrollbar;
};
Texture decodeFrontendPortrait(const Bytes &asset);
FrontendResultsArtwork loadFrontendResultsArtwork(const std::string &directory,const std::string &executable);
struct FrontendResultsScrollbar {
    float upAlpha=0,downAlpha=0;
    void advance(bool moreAbove,bool moreBelow,float dt);
    std::vector<FrontendStatDraw> draws(bool moreAbove,bool moreBelow,uint32_t held,int x=290,int y=30,int length=144) const;
};
std::string frontendResultsTime(float seconds);
std::string frontendFinishTime(float seconds);
struct FrontendFinishCommand;
struct FrontendFinishTextLayer {Texture texture;unsigned command=0,font=0;int offsetX=0,offsetY=0;bool shadow=false,right=false,centered=false;std::string text;};
struct FrontendFinishPanel {std::vector<FrontendFinishTextLayer> layers;std::array<Texture,3> trophies;};
std::vector<FrontendFinishTextLayer> renderFrontendTextLayers(const FrontendFonts &,const std::vector<FrontendFinishCommand> &);
FrontendFinishPanel renderFrontendFinish(const FrontendFonts &,const std::string &spriteBlock,const std::vector<FrontendFinishCommand> &);
struct FrontendResultEntry {
    unsigned pilot=0;
    int position=1; // Retail can retain -1 for an opponent with zero progress.
    // A negative value means no completed time is available; never show elapsed
    // driving time here as though an unfinished rival had crossed the finish.
    float totalTime=-1;
};
struct FrontendResultsPanel {
    Texture base;
    // Each row is baked once. Scrolling and fades happen on the GPU.
    std::vector<Texture> rows;
};
FrontendResultsPanel renderFrontendResults(const FrontendFonts &,const FrontendResultsArtwork &,
    const std::vector<FrontendResultEntry> &,int localPlace,const std::string &profile,int prize);
using FrontendUpgradeSprites=std::array<Texture,7>;
FrontendUpgradeSprites readFrontendUpgradeSprites(const std::string &blockPath);
std::vector<FrontendStatDraw> frontendUpgradeGridDraws(unsigned selected,const std::array<uint8_t,7> &health,float phase);
Texture renderFrontendUpgradeGrid(const FrontendUpgradeSprites &,unsigned selected,const std::array<uint8_t,7> &health,float phase);
std::vector<FrontendStatDraw> frontendStatDraws(const FrontendStatComparison &,uint32_t random=0);
uint8_t frontendStatDifferenceAlpha(uint32_t random);
enum class FrontendStatLayer {All,Static,Difference};
// Original I4 sprites: bar, window, row, bottom light, curved edge, selected-row marker.
using FrontendStatSprites=std::array<Texture,6>;
Texture renderFrontendUpgradePanel(const FrontendFonts &,const FrontendUpgradeSprites &,const FrontendStatSprites &,
    const PodStats &,const CareerProfile &,unsigned selected,const std::string &partName,const std::string &status);
FrontendStatSprites readFrontendStatSprites(const std::string &blockPath);
Texture decodeFrontendIntensitySprite(const Bytes &asset,bool saturated=false);
Texture renderFrontendStats(const FrontendFonts &fonts,const FrontendStatSprites &sprites,
                            const std::array<float,7> &bars);
Texture renderFrontendStats(const FrontendFonts &,const FrontendStatSprites &,const FrontendStatComparison &,
                            FrontendStatLayer layer=FrontendStatLayer::All);
struct FrontendDeal {
    std::string offeredName,fittedName;unsigned offeredHealth=255,fittedHealth=255;
    int price=0,trade=0,money=0;
    bool operator==(const FrontendDeal &b) const {return offeredName==b.offeredName&&fittedName==b.fittedName&&offeredHealth==b.offeredHealth&&fittedHealth==b.fittedHealth&&price==b.price&&trade==b.trade&&money==b.money;}
};
using FrontendDealSprites=std::array<Texture,12>;
FrontendDealSprites readFrontendDealSprites(const std::string &blockPath);
std::vector<FrontendStatDraw> frontendDealDraws(unsigned offeredHealth,unsigned fittedHealth,float offset=0);
Texture renderFrontendDeal(const FrontendFonts &,const FrontendDealSprites &,const FrontendDeal &);
std::vector<FrontendStatDraw> frontendDroidDealDraws(float offset=0);
Texture renderFrontendDroidDeal(const FrontendFonts &,const FrontendDealSprites &,int money);
}
