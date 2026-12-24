// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
namespace rq {
struct SunFlareElement {
    int sprite=-1;
    float factor=0,scale=0;
    std::array<uint8_t,3> colour{};
};
struct CourseSun {
    unsigned slot=0;
    int sprite=-1;
    Vec3 position{};
    float scale=0;
    std::array<uint8_t,4> colour{};
    std::array<SunFlareElement,8> flares;
};
struct SunFlareRules {
    std::array<Vec3,8> positions{};
    std::array<float,8> scales{};
    Vec3 secondPosition{};float secondScale=0,dimScale=0;
    float one=0,half=0,sizeSlope=0,sizeBase=0,flareAlpha=0,referenceWidth=0,referenceHeight=0;
    float occlusionStep=0,centreScale=0,fullAlpha=0,inverseAlpha=0,sunPause=0,flareLimit=0,flarePause=0;
    std::array<float,4> flareSizes{};
    double flashScale=0;
};
SunFlareRules readSunFlareRules(const std::string &executable);
std::vector<CourseSun> originalCourseSuns(const SunFlareRules &,unsigned planet,unsigned course,unsigned localPlayers=1);
struct SunFlareDraw {
    int sprite=-1,x=0,y=0;
    bool visible=false;
    float sx=0,sy=0;
    std::array<uint8_t,4> colour{};
};
struct SunFlareFrame {std::vector<SunFlareDraw> sprites;int flashAlpha=0;};
// Inputs are original projected pixels and an8x8blocked-pixel count, not a timer.
// Output positions use the original320x240sprite reference coordinate system.
SunFlareFrame originalSunFlareFrame(const SunFlareRules &,const CourseSun &,int width,int height,
    int x,int y,unsigned occlusion,bool paused,float pauseScroll,bool flaresEnabled);
// Counts the original8x8patch,including the viewport-border and invalid-X rules.
// blocked contains64row-major samples:one means a depth value before the far plane.
unsigned originalSunOcclusion(int width,int height,int x,int y,const std::array<uint8_t,64> &blocked);
struct SunFlareArtwork {std::array<Texture,3> textures;}; // glow28,flare109,sun86
SunFlareArtwork loadSunFlareArtwork(const std::string &spriteBlock);
Texture decodeSunFlareSprite(const Bytes &asset);
}
