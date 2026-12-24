// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
namespace rq {
struct SphereResolution {
    bool hit = false;
    Vec3 position, normal, direction, point;
};
// Original capped-sphere query (0x444200 / 0x442090 / 0x444300).
// All arguments remain in original game units. The caller supplies ordered faces.
class OriginalSphereQuery {
    Vec3 center, up, closest, normal;
    float radius, upper, lower, radiusSquared, distanceSquared;
    bool recorded = false;
    void record(Vec3 point, Vec3 faceNormal, float distance);
    void edges(Vec3 reference, Vec3 a, Vec3 b, Vec3 c, Vec3 faceNormal);
    void clipped(Vec3 reference, Vec3 a, Vec3 b, Vec3 c, Vec3 faceNormal, float distance);

  public:
    unsigned selectedFace = ~0u;
    OriginalSphereQuery(Vec3 center, float radius, Vec3 up, float upper = 1, float lower = -1);
    void triangle(Vec3 a, Vec3 b, Vec3 c, Vec3 faceNormal, float planeDistance, bool bothFaces,
                  unsigned face = 0);
    SphereResolution resolve() const;
};
} // namespace rq
