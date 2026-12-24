#pragma once
#include "math.hpp"
#include <array>
namespace rq {
// Planes are extracted in the mesh's coordinate space, including world scale.
// Keep tangent/uncertain bounds; this only rejects wholly invisible spheres.
class SceneVisibility {
    struct Plane {
        Vec3 normal;
        float offset;
    };
    std::array<Plane, 6> planes;

  public:
    explicit SceneVisibility(const Mat4 &clip) {
        for (int axis = 0; axis < 3; ++axis)
            for (int side = 0; side < 2; ++side) {
                const float sign = side ? -1.f : 1.f;
                Plane &p = planes[axis * 2 + side];
                p.normal = {clip.m[3] + sign * clip.m[axis], clip.m[7] + sign * clip.m[4 + axis],
                            clip.m[11] + sign * clip.m[8 + axis]};
                p.offset = clip.m[15] + sign * clip.m[12 + axis];
                const float norm = length(p.normal);
                if (norm > 0 && std::isfinite(norm)) {
                    p.normal = p.normal * (1.f / norm);
                    p.offset /= norm;
                } else {
                    p = {}; // Degenerate plane must never reject geometry.
                }
            }
    }
    bool intersects(Vec3 center, float radius) const {
        for (const Plane &p : planes)
            if (dot(p.normal, center) + p.offset < -radius - .01f)
                return false;
        return true;
    }
};
} // namespace rq
