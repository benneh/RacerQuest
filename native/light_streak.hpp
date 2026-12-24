// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
namespace rq {
struct Bytes;
struct Texture;
struct LightStreakPoint {bool valid=false;Vec3 position{};};
using LightStreakPoints=std::array<LightStreakPoint,40>;
LightStreakPoints readLightStreakPoints(const Bytes &model);
struct LightStreakRules {float range=0,nearDistance=0,initialSize=0,sizeNumerator=0,maxSize=0,pivot=0,rotationScale=0,farRange=0;};
LightStreakRules readLightStreakRules(const std::string &executable);
LightStreakRules lightStreakCourseRules(LightStreakRules,unsigned planet,unsigned course);
bool originalLightStreakSprites(unsigned planet,unsigned course,unsigned localPlayers=1);
struct LightStreakProjection {float x=-1000,y=-1000,depth=0,distance=0;};
struct LightStreakDraw {
    int sprite=-1,x=0,y=0;
    bool visible=false;
    float rotation=0,scaleX=0,scaleY=0;
    std::array<uint8_t,4> colour{};
};
struct LightStreakState {
    LightStreakPoints points;
    std::array<float,40> sampledDepth{};
    std::array<int,40> sampleX{},sampleY{};
    std::array<LightStreakDraw,20> draws;
    void setup(LightStreakPoints,bool sprites);
    // sampledDepth is a caller-supplied boundary from the prior scene-depth
    // sample. This component does not acquire GPU depth or perform VR drawing.
    unsigned update(const LightStreakRules &,Vec3 camera,int width,int height,bool paused,
                    const std::function<LightStreakProjection(unsigned,Vec3)> &project);
};
}
