// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend.hpp"
#include "frontend_font.hpp"
#include "sound_events.hpp"
namespace rq {
enum class FrontendCourseOption : unsigned {Mirror,Winnings,Laps,Racers,AiSpeed,Demo,Cutscene};
bool frontendCourseMirrorUnlocked(bool tournament,uint8_t globalFlags,const std::array<uint16_t,4> &bestPlaces);
std::vector<FrontendCourseOption> frontendCourseOptions(bool tournament,bool network,bool mirrorUnlocked,bool prizeAvailable);
struct FrontendCourseOptionState {
    int selected=0,players=1,laps=3,aiSpeed=2,winnings=1,racers=12,splitRacers=2,demo=0,cutscene=-1;
    bool mirror=false;
    // Original pressed-input bits: up4000,down8000,left10000,right20000.
    SoundEvents advance(const std::vector<FrontendCourseOption> &,uint32_t pressed);
};
struct FrontendCourseWinningsLabels {
    std::string winnings,amount;
    std::array<std::string,3> purses;
    std::array<std::string,4> places;
    std::string mirror,on,off,laps,racers,aiSpeed,number;
    std::array<std::string,3> speeds;
};
FrontendCourseWinningsLabels readFrontendCourseWinningsLabels(const std::string &executable);
std::vector<FrontendFinishCommand> frontendCourseWinnings(const FrontendCourseWinningsLabels &,
    unsigned purse,unsigned circuit,unsigned places,bool selected,float phase);
Texture renderFrontendCourseWinnings(const FrontendFonts &,const std::vector<FrontendFinishCommand> &,
    const FrontendHorizontalAxisArtwork *axis=nullptr);
// Retail course-info rows, including the row offset applied by TextMenu.
std::vector<FrontendFinishCommand> frontendCourseOptionCommands(const FrontendCourseWinningsLabels &,
    const std::vector<FrontendCourseOption> &,const FrontendCourseOptionState &,unsigned circuit,unsigned places,float phase);
FrontendHubPanel renderFrontendCourseOptions(const FrontendFonts &,const FrontendCourseWinningsLabels &,
    const FrontendCourseOptionState &,unsigned selected,const std::string &course);
struct FrontendCourseRecord {float seconds=3599.99f;unsigned pilot=0;std::string holder;};
struct FrontendCourseInfoSnapshot {
    unsigned track=0,required=4;
    bool tournament=false,prize=false;
    std::array<FrontendCourseRecord,2> records; // Three laps, best lap.
};
struct FrontendCourseInfoLabels {
    std::string title,pilot,holder,favorite,missing,precise;
    std::string tournament,freePlay,race,fourth;
    std::array<std::string,4> circuits;
    std::array<std::string,2> records,minimum;
    std::array<std::string,25> tracks;
    std::array<std::string,23> pilots;
    std::array<unsigned,25> favorites{};
    std::array<unsigned,23> portraits{};
    float recordLimit=3599.99f;
};
struct FrontendCourseInfoArtwork {
    FrontendCourseInfoLabels labels;
    std::array<Texture,23> portraits;
    // Retail 128x64 planet-preview images used by UI sprite slots 69..76.
    std::array<Texture,8> planetPreviews;
    FrontendHorizontalAxisArtwork axis;
    // Retail CourseSelectionMenu assets: third/second/first, race tile,
    // selected tile and tile frame (sprite IDs 92..97).
    std::array<Texture,3> courseMedals;
    std::array<Texture,4> leagueScrollbar; // Arrow, backplate, focus glow, connecting bar.
    Texture courseTile,courseSelected,courseFrame;
};
constexpr int leagueUpAction=73,leagueDownAction=74,firstCourseTileAction=75;
struct FrontendCourseSelectionSnapshot {
    bool tournament=false;
    unsigned circuit=0,selected=0,count=0;
    std::array<unsigned,7> tracks{};
    std::array<bool,7> playable{};
    // Original packed result value: 0 none, 1 first, 2 second, 3 third.
    std::array<unsigned,7> places{};
};
// Retail draws sprites 69..76 on CourseSelectionMenu, not CourseInfo.
bool frontendCoursePreviewVisible(bool courseInfo);
FrontendCourseInfoLabels readFrontendCourseInfoLabels(const std::string &executable);
FrontendCourseInfoArtwork loadFrontendCourseInfoArtwork(const std::string &directory,const std::string &executable);
std::vector<FrontendFinishCommand> frontendCourseInfoCommands(const FrontendCourseInfoLabels &,const FrontendCourseInfoSnapshot &);
std::vector<FrontendStatDraw> frontendCourseInfoPortraits(const FrontendCourseInfoLabels &,const FrontendCourseInfoSnapshot &);
void blitFrontendCourseInfoPortraits(Texture &,const FrontendCourseInfoArtwork &,const FrontendCourseInfoSnapshot &);
FrontendHubPanel renderFrontendCourseSelection(const FrontendFonts &,const FrontendCourseInfoArtwork &,
    const FrontendMenuTheme *,const FrontendCourseSelectionSnapshot &,int selected,float phase=0);
FrontendHubPanel renderFrontendCourseOptions(const FrontendFonts &,const FrontendCourseWinningsLabels &,
    const std::vector<FrontendCourseOption> &,const FrontendCourseOptionState &,unsigned circuit,unsigned places,
    unsigned selected,const std::string &course,bool locked=false,
    const FrontendCourseInfoArtwork *art=nullptr,const FrontendCourseInfoSnapshot *info=nullptr);
}
