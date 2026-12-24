// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hover_pads.hpp"
#pragma clang fp contract(off)
namespace rq {
namespace {
Vec3 scaleAdd(Vec3 a, float scale, Vec3 b) {
    return {float(double(b.x) * scale + a.x), float(double(b.y) * scale + a.y),
            float(double(b.z) * scale + a.z)};
}
Vec3 preciseCross(Vec3 a, Vec3 b) {
    return {float(double(a.y) * b.z - double(a.z) * b.y), float(double(a.z) * b.x - double(a.x) * b.z),
            float(double(a.x) * b.y - double(a.y) * b.x)};
}
} // namespace
float updateOriginalHoverPads(HoverPads &pads, const PodVisualOffsets &offsets, Vec3 right, Vec3 forward,
                              Vec3 up, Vec3 position, Vec3 normal, float ground, int lodDistance) {
    std::array<Vec3, 4> local{{{},
                               offsets.rightEngine,
                               {-offsets.rightEngine.x, offsets.rightEngine.y, offsets.rightEngine.z},
                               offsets.cockpit}};
    std::array<float, 4> clearance;
    for (unsigned i = 0; i < local.size(); ++i) {
        auto p = local[i];
        Vec3 offset = scaleAdd(scaleAdd(right * p.x, p.y, forward), p.z, up);
        Vec3 projected = position + offset;
        if (normal.z >= .05f || normal.z <= -.05f) {
            // x87 retains the plane offset until both outputs have been stored.
            double delta = (-double(offset.x) * normal.x - double(offset.y) * normal.y) / normal.z - offset.z;
            clearance[i] = float(ground - delta);
            projected.z = float(delta + projected.z - ground);
        } else {
            projected.z -= ground;
            clearance[i] = ground;
        }
        auto &m = pads.transforms[i];
        if (double(float(lodDistance) - 40.f) * double(.01666666753590107f) >= 1 || clearance[i] <= 0) {
            m.m[14] = -100000;
        } else {
            m = Mat4{};
            Vec3 r = preciseCross(forward, normal);
            Vec3 f = preciseCross(normal, r);
            r = r * .004f;
            f = f * .004f;
            Vec3 u = normal * .004f;
            m.m[0] = r.x;
            m.m[1] = r.y;
            m.m[2] = r.z;
            m.m[4] = f.x;
            m.m[5] = f.y;
            m.m[6] = f.z;
            m.m[8] = u.x;
            m.m[9] = u.y;
            m.m[10] = u.z;
            m.m[12] = projected.x;
            m.m[13] = projected.y;
            m.m[14] = projected.z;
        }
    }
    float distance = clearance[1];
    if (clearance[2] > 0 && clearance[2] < distance)
        distance = clearance[2];
    return distance >= 0 ? distance - 2 : ground >= 0 ? ground : 100000;
}
} // namespace rq
