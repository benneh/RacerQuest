// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
namespace rq {
struct CollisionPlane {
    Vec3 normal;
    float offset = 0;
};
CollisionPlane originalCollisionPlane(Vec3 a, Vec3 b, Vec3 c);
// Original game coordinates and a unit direction. Equal-distance hits retain
// the existing face; rayLimit and current closest distance are separate inputs.
bool originalRayTriangle(Vec3 a, Vec3 b, Vec3 c, CollisionPlane plane, Vec3 origin, Vec3 direction,
                         float rayLimit, unsigned acceptedFaces, float &distance, Vec3 &point, Vec3 &normal);
} // namespace rq
