// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
struct MovementControlState {
    float turnRate = 0, turnTarget = 0, autoTilt = 0, contactKick = 0;
    float pitchRate = 0, pitchTarget = 0;
    Vec3 beforeAngles, angles;
    uint32_t terrain = 0, splineTerrain = 0;
};
// VA 0x47ab40 control/gravity sequencing around IntegrateMotion. Scene collision
// context is owned by the caller; the callback must execute the actual movement.
void updateOriginalMovementControl(MotionState &motion, GravityState &gravity,
                                   const OrientationState &orientation, WallState &wall,
                                   MovementControlState &control, const PodStats &stats, Vec3 &position,
                                   Vec3 &previous, unsigned damagedSides, double dt,
                                   const std::function<Vec3(Vec3)> &integrate, Vec3 worldDown = {0, 0, -1},
                                   float gravityScale = 8);
} // namespace rq
