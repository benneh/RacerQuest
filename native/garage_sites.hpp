// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend.hpp"
#include "physics.hpp"
#include <functional>
namespace rq {
struct GarageWorkSite {
    unsigned kind=0,targetHeader=0,partHeader=0,probes=0;
    int state=8;Vec3 point,position;float heading=0;
};
std::array<unsigned,4> originalGarageWorkOrder(OriginalRandom &);
using GarageSurfaceProbe=std::function<Vec3(unsigned targetHeader,Vec3 query)>;
GarageWorkSite originalGarageWorkSite(unsigned kind,const FrontendGarageBounds &,
    const std::array<Mat4,3> &parts,bool rightEngine,bool leftEngine,OriginalRandom &,
    const GarageSurfaceProbe &);
Vec3 originalGarageWorkerPosition(unsigned kind,Vec3 surfacePoint);
std::array<FrontendActorProfile,2> originalGarageBackground(const FrontendGarageBounds &,OriginalRandom &);
}
