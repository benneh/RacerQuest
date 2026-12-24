// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "seat_grip_alignment.hpp"
#include <istream>
#include <ostream>
#include <string>
namespace rq {
inline Mesh cockpitGripGuideMesh() {
    Mesh mesh;
    // Thin rings identify the grab centre without covering the original handle.
    for (unsigned axis = 0; axis < 3; ++axis)
        for (unsigned i = 0; i < 24; ++i) {
            const float a = i * 6.2831853f / 24, b = (i + 1) * 6.2831853f / 24;
            const unsigned first = unsigned(mesh.vertices.size());
            for (const auto sample : {std::array<float,2>{a,.019f}, {b,.019f}, {b,.021f}, {a,.021f}}) {
                const float x = std::cos(sample[0]) * sample[1], y = std::sin(sample[0]) * sample[1];
                Vertex vertex{axis == 0 ? Vec3{x,y,0} : axis == 1 ? Vec3{x,0,y} : Vec3{0,x,y}};
                vertex.color[0] = 70; vertex.color[1] = 220; vertex.color[2] = 255;
                mesh.vertices.push_back(vertex);
            }
            for (unsigned index : {0u,1u,2u,0u,2u,3u}) mesh.indices.push_back(first+index);
        }
    return mesh;
}
struct CockpitGripSolution {
    float yawDegrees = 0;
    // Tracking metres, in the calibrated seated axes. Applied to the captured
    // head origin, so live head/eye/controller poses retain their common frame.
    Vec3 originShift;
};
struct CockpitSeatCalibration {
    bool active = false;
    CockpitGripSolution fit;
};
inline Mat4 cockpitTrackingOrigin(const Mat4 &head, float legacyYaw, const CockpitSeatCalibration &seat) {
    return seatedTrackingOrigin(head, seat.active ? seat.fit.yawDegrees : legacyYaw) *
           Mat4::translation(seat.active ? seat.fit.originShift : Vec3{});
}
inline std::array<Vec3, 2> cockpitGripTargets(const Mat4 &part, const std::array<Vec3, 2> &anchors,
                                            Vec3 viewPosition, float viewYaw) {
    std::array<Vec3, 2> targets;
    const Mat4 inverseYaw = inverseRigid(Mat4::yaw(viewYaw));
    for (unsigned i = 0; i < 2; ++i)
        targets[i] = inverseYaw.point((gameToVR(part.point(anchors[i])) - viewPosition) *
                                     drivingRenderScale);
    return targets;
}
inline Mat4 cockpitGripGuidePose(const Mat4 &origin, Vec3 target, float worldScale, float seatHeight) {
    return origin * Mat4::translation((target - Vec3{0, seatHeight, 0}) * worldScale);
}
inline void saveCockpitSeats(std::ostream &out, const std::array<CockpitSeatCalibration, 23> &seats) {
    out << " cockpit_seats_v1";
    for (const auto &seat : seats)
        out << ' ' << int(seat.active) << ' ' << seat.fit.yawDegrees << ' ' << seat.fit.originShift.x
            << ' ' << seat.fit.originShift.y << ' ' << seat.fit.originShift.z;
}
inline void loadCockpitSeats(std::istream &in, std::array<CockpitSeatCalibration, 23> &seats) {
    std::string tag;
    if (!(in >> tag) || tag != "cockpit_seats_v1") return;
    std::array<CockpitSeatCalibration, 23> parsed{};
    for (auto &seat : parsed) {
        int active;
        if (!(in >> active >> seat.fit.yawDegrees >> seat.fit.originShift.x >>
              seat.fit.originShift.y >> seat.fit.originShift.z) || (active != 0 && active != 1) ||
            !std::isfinite(seat.fit.yawDegrees) || std::abs(seat.fit.yawDegrees) > 30 ||
            !std::isfinite(length(seat.fit.originShift)) || length(seat.fit.originShift) > .6f)
            return; // Reject partial/corrupt blocks atomically.
        seat.active = active != 0;
    }
    seats = parsed;
}
inline bool solveCockpitGripAlignment(const Mat4 &head, const Mat4 &left, const Mat4 &right,
                                     const std::array<Vec3, 2> &targets, float worldScale,
                                     float seatHeight, CockpitGripSolution &result) {
    float handYaw;
    // The authored grips are below the eyes; allow looking down at them while
    // still rejecting a nearly vertical head pose whose horizontal yaw is unstable.
    if (!gripSeatYawDegrees(head, left, right, handYaw, .15f, .1f) ||
        !std::isfinite(worldScale) || worldScale < .25f || worldScale > 3 ||
        !std::isfinite(seatHeight) || std::abs(seatHeight) > 2)
        return false;
    for (auto target : targets)
        if (!std::isfinite(length(target))) return false;
    const auto axis = targets[1] - targets[0];
    if (axis.x <= 0 || std::hypot(axis.x, axis.z) < .1f) return false;
    const float targetYaw = std::atan2(-axis.z, axis.x) * 57.2957795f;
    const float yaw = handYaw - targetYaw;
    if (std::abs(yaw) > 30) return false;
    const Mat4 base = seatedTrackingOrigin(head, yaw);
    const Vec3 middle = inverseRigid(base).point((left.point({}) + right.point({})) * .5f);
    const Vec3 targetMiddle = (targets[0] + targets[1]) * .5f - Vec3{0, seatHeight, 0};
    const Vec3 shift = middle - targetMiddle * worldScale;
    if (length(shift) > .6f) return false;
    const Mat4 origin = base * Mat4::translation(shift);
    const Mat4 hands[]{left, right};
    for (unsigned i = 0; i < 2; ++i) {
        const Vec3 mapped = inverseRigid(origin).point(hands[i].point({})) * (1.f / worldScale) +
                            Vec3{0, seatHeight, 0};
        // Do not silently stretch the world or accept badly mismatched hand spacing.
        if (length(mapped - targets[i]) * worldScale > .06f) return false;
    }
    result = {yaw, shift};
    return true;
}
} // namespace rq
