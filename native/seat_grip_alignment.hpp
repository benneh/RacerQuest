// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "pod_view.hpp"
#include "racer_data.hpp"
namespace rq {
// Optional yaw-only calibration from physical hand separation. Controller aim
// rotations never enter the calculation. Keep accepted seat height/steering intact.
inline bool gripSeatYawDegrees(const Mat4 &head, const Mat4 &left, const Mat4 &right, float &degrees,
                               float minimumHeadHorizontal = .5f, float minimumSpan = .18f) {
    for (const auto *pose : {&head, &left, &right})
        for (float value : pose->m)
            if (!std::isfinite(value)) return false;
    if (std::hypot(head.m[8], head.m[10]) < minimumHeadHorizontal) return false;
    const auto a = left.point({}), b = right.point({}), axis = b - a;
    const float span = std::hypot(axis.x, axis.z);
    if (span < minimumSpan || span > .8f || std::abs(axis.y) > .12f) return false;
    const auto middle = inverseRigid(seatedTrackingOrigin(head)).point((a + b) * .5f);
    if (middle.z > -.1f || middle.z < -.85f || std::abs(middle.x) > .4f ||
        middle.y > .1f || middle.y < -.8f) return false;
    const float delta = std::atan2(-axis.z, axis.x) - std::atan2(head.m[8], head.m[10]);
    const float offset = std::atan2(std::sin(delta), std::cos(delta)) * 57.2957795f;
    if (std::abs(offset) > 30.f) return false;
    degrees = offset;
    return true;
}
struct SeatGripAlignment {
    bool active = false;
    void begin() { active = true; }
    void cancel() { active = false; }
    bool captureNow(const Mat4 &head, const Mat4 &left, const Mat4 &right,
                    bool tracked, bool heldBoth, float &result) {
        if (!active || !tracked || !heldBoth || !gripSeatYawDegrees(head, left, right, result))
            return false;
        cancel();
        return true;
    }
};
// Small physical-space grip guides shown only during explicit calibration.
// They follow a held controller; they are not authored per-pilot throttle meshes.
inline Mesh seatGripGuideMesh() {
    Mesh mesh;
    constexpr unsigned sides = 12;
    for (unsigned i = 0; i < sides; ++i) {
        const float a = float(i) * 6.2831853f / sides, b = float(i + 1) * 6.2831853f / sides;
        const unsigned first = unsigned(mesh.vertices.size());
        for (const auto p : {Vec3{.025f * std::cos(a), -.05f, .025f * std::sin(a)},
                             Vec3{.025f * std::cos(b), -.05f, .025f * std::sin(b)},
                             Vec3{.025f * std::cos(b), .05f, .025f * std::sin(b)},
                             Vec3{.025f * std::cos(a), .05f, .025f * std::sin(a)}}) {
            Vertex v{p};
            v.color[0] = 70; v.color[1] = 220; v.color[2] = 255;
            mesh.vertices.push_back(v);
        }
        for (unsigned index : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + index);
    }
    return mesh;
}
} // namespace rq
