// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
namespace rq {
struct GarageSurfaceHit {
    float distanceSquared=-1;Vec3 point,normal;
    // TriangleImpl returns x87 width; its caller compares before storing float.
    double comparisonDistance=-1;
};
// Original 0x480dc0. Distances are squared original game units. A nonpositive
// limit disables the plane-distance early rejection, as in the owned game.
GarageSurfaceHit originalGarageClosestTriangle(Vec3 query,Vec3 a,Vec3 b,Vec3 c,float limit);
// Retained local point/direction transformed by the current attachment frame.
// Directions are deliberately not renormalized: the original preserves scale.
struct GarageAttachmentPose {Vec3 point,direction;};
GarageAttachmentPose garageAttachmentPose(const Mat4 &,Vec3 localPoint,Vec3 localDirection);
}
