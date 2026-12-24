// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
struct SplineOrientationState {
    float lookAhead = .01f, tubeAngle = 0, pitchRate = 0, turnTarget = 0;
};
// VA 0x47a610. Spline sampling is supplied by the route owner. The look-ahead
// value is the same field used by the ordinary AI autopilot.
void updateOriginalSplineOrientation(OrientationState &orientation, SplineOrientationState &state,
                                     Vec3 &position, Vec3 proposed, float inputBank, double dt,
                                     const std::function<Vec3(float)> &splinePosition);
} // namespace rq
