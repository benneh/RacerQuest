// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include "route.hpp"
#include <cstdint>
#include <vector>
namespace rq {
struct RadarRacer {uint32_t flags=0;Vec3 position;};
struct RadarDot {int type=0;int16_t x=0,y=0;};
struct RadarInput {
    int mode=2,localPlayers=1,planet=0,track=0;
    bool mirror=false;
    Vec3 viewPosition,viewForward{0,1,0},startPosition,startSide{1,0,0};
    int local=-1;
    float alpha=0;
    double dt=0;
    // Relative XY samples returned by retail0x480170,not route control points.
    std::vector<Vec3> trackPoints;
    std::vector<RadarRacer> racers;
};
struct RadarPlan {
    int mode=2;
    float alpha=0,range=0,density=0;
    bool collect=false;
    std::vector<RadarDot> dots;
};
// Single-player near/far/off branch of0x45f230 and capped0x44fef0 queue.
// Spline collection,artwork/dot rasterization and VR placement are separate.
RadarPlan planOriginalRaceRadar(const RadarInput &);
struct RadarSamples {unsigned total=0;std::vector<Vec3> points;};
//0x480170 retains total hits even when the output array has reached capacity.
RadarSamples collectOriginalRadarSamples(const Route &,Vec3 center,float range,float density,
                                        int variant=0,unsigned maximum=170);
} // namespace rq
