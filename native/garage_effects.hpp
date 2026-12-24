// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend.hpp"
#include "physics.hpp"
#include "terrain_lighting.hpp"
namespace rq {
struct GarageEffectMetadata {double begin=0,end=0;};
GarageEffectMetadata readGarageEffectMetadata(const std::string &executable);
struct GarageWorkerEffects {
    bool sparkVisible=false,auxiliaryVisible=false,groundVisible=false;
    Mat4 spark,auxiliary,ground;
};
struct GarageWorkEffects {
    std::array<GarageWorkerEffects,4> workers;
    TerrainLight light{0,{80,75,50},{255,255,200},{0,0,-40000}};
    void advance(const GarageEffectMetadata &,unsigned count,const std::array<Vec3,4> &positions,
                 const std::array<float,4> &clocks,const FrontendCamera &,OriginalRandom &);
};
}
