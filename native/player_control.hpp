// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
// Parts of the original's player control (0x46bec0, 0x46b5a0, 0x46cf00), checked by
// tools/original_player_control_oracle.py. Stick units are the original's -1..1.
// Engine parts hurt past 80%, and a side under repair, drag the steering towards them.
float originalDamageSteering(uint32_t flags0, uint32_t flags1, const EngineDamageState &damage, bool damagedSide);
// Turn rate demanded by a stick position, before nose trim: 1 is the pod's best rate.
float originalSteeringDemand(float stick);
// Roll eases over about a third of a second and needs a speed of 200.
void easeOriginalManualRoll(float &roll, float target, float speed, double dt, float referenceRate = 0);
// Our steering modes ask for a share of the best turn rate. Full lock stands for a
// fully pushed stick, whose spare demand keeps turns tight while the nose is down.
float steeringTurnShare(float share, float damageSteering, float pitch);
// The same for a thumbstick, with nothing between it and the original's own sums.
float stickTurnShare(float stick, float damageSteering, float pitch);
// The original's throttle axis runs from -1 to 1. It reaches full thrust at 85% of
// its travel, but only counts as accelerating past 75% and charges a boost past 80%.
struct ThrottleAxis {
    float thrust = 0, position = 0;
};
ThrottleAxis originalThrottleAxis(float travel);
} // namespace rq
