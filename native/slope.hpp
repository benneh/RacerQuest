// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
// Original normal (0x4791d0) and magnetic (0x479550) downhill force/auto-turn.
// Returns the original gradient scratch vector; updates the stored velocity/kick.
Vec3 applyOriginalSlopeSteering(Vec3 &velocity, float &autoTilt, Vec3 normal, Vec3 forward, Vec3 worldDown,
                                float groundDistance, float speed, bool magnet, double dt,
                                float referenceRate = 0);
} // namespace rq
