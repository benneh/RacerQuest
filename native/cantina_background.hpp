// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend.hpp"
#include "physics.hpp"
namespace rq {
struct CantinaVisitors {
    unsigned standingPilot=1;
    int seatedPilot=-1; // Original type-one droid placeholder has state zero.
};
CantinaVisitors originalCantinaVisitors(uint32_t unlockedPilots,OriginalRandom &);
struct CantinaBackgroundMetadata {
    std::array<FrontendActorProfile,2> actors;
    std::array<Vec3,3> seats;
    Vec3 standingPosition;
    float headingRange=360;
};
CantinaBackgroundMetadata readCantinaBackgroundMetadata(const std::string &executable);
struct CantinaBackgroundLayout {
    std::array<FrontendActorProfile,2> actors;
    Vec3 standingPosition,visitorPosition;
    float standingHeading=0;
    unsigned visitorWaypoint=10,patronWaypoint=11;
    int visitorState=17;
};
CantinaBackgroundLayout originalCantinaBackground(const CantinaBackgroundMetadata &,bool visitorIsDroid,OriginalRandom &);
}
