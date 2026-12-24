// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend.hpp"
#include "physics.hpp"
namespace rq {
struct FrontendVehicleIntroMetadata {
    Vec3 initialEye,initialTarget,platformTarget,finalEye,walkTarget,restorePosition;
    float randomScale=0,randomRange=0,heightScale=0,lookSubtract=0,planetScale=0,headingRange=0;
    std::array<float,23> pilotHeights{};
};
FrontendVehicleIntroMetadata readFrontendVehicleIntroMetadata(const std::string &executable);
// Only the screen18 droid path: state6/clip11 ->10/clip8 ->11/clip9.
int originalIntroDroidNextState(int state,float clipTime,float clipEnd);
struct FrontendVehicleIntroActorEntry {
    unsigned slot=0;int animation=0;
    Vec3 position,target;
    float heading=0,targetHeading=0;
};
struct FrontendVehicleIntroPlacement {
    unsigned selectedSlot=0;
    std::array<FrontendVehicleIntroActorEntry,2> actors;
    Vec3 restorePosition;
    float idleDelayOverride=-1;
};
FrontendVehicleIntroPlacement frontendVehicleIntroPlacement(const FrontendVehicleIntroMetadata &,bool tournament,const std::array<unsigned,2> &actorKinds,OriginalRandom &);
struct FrontendVehicleIntroInput {
    FrontendCamera camera;
    Vec3 actorPosition,trackingPoint;
    unsigned actorKind=2;
    float actorHeight=0,dt=0;
    bool cameraMoving=false,accept=false,cancel=false,visible=true;
};
struct FrontendVehicleIntroFrame {
    bool rewindAudio=false,restoreActor=false,actorTargetChanged=false,drawPlanet=false;
    int actorAnimation=-1;
    std::optional<FrontendCamera> camera;
    Vec3 actorTarget,restorePosition,cameraTarget;
    float planetAmount=0;
};
struct FrontendVehicleIntroState {
    unsigned phase=0,planet=0;
    float remaining=3,transition=1;
    bool started=false,done=false;
    FrontendVehicleIntroFrame advance(const FrontendVehicleIntroMetadata &,const FrontendVehicleIntroInput &,OriginalRandom &);
};
}
