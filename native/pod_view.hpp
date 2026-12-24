// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
// Provisional seated VR calibration: 0.5 metres per original game unit.
// Asset coordinates use 0.01 units; physics continues to use original units.
constexpr float drivingRenderScale = 50.f;
inline Mat4 uniformScale(float scale) {
    Mat4 m;
    m.m[0] = m.m[5] = m.m[10] = scale;
    return m;
}
inline Mat4 podBodyPose(Vec3 position, Vec3 forward, Vec3 up) {
    forward = normalize(forward);
    Vec3 right = normalize(cross(forward, up));
    up = normalize(cross(right, forward));
    const Vec3 axes[] = {gameDirectionToVR(right), gameDirectionToVR(up), gameDirectionToVR(forward) * -1.f,
                         gameToVR(position)};
    Mat4 m;
    for (int i = 0; i < 4; ++i) {
        m.m[i * 4] = axes[i].x;
        m.m[i * 4 + 1] = axes[i].y;
        m.m[i * 4 + 2] = axes[i].z;
    }
    return m;
}
inline Vec3 seatedViewPosition(const Mat4 &body, PodVisualOffsets offsets, Vec3 seatedEye, float lift = .4f) {
    // Adult VR eye height: user requested 20 cm above the child's model eye anchor.
    // At the calibrated 0.5 m/game-unit scale this is 0.4 original units.
    return body.point(gameToVR(offsets.cockpit + seatedEye + Vec3{0, 0, lift}));
}
inline bool controllerSeatYawDegrees(const Mat4 &head, const Mat4 &left, const Mat4 &right, float &degrees) {
    // A deliberate seated-forward calibration, independent of steering neutral.
    // Average horizontal headings equally, so raising one tip cannot weight it less.
    Vec3 headings[3];
    const Mat4 *poses[] = {&head, &left, &right};
    for (int i = 0; i < 3; ++i) {
        for (float value : poses[i]->m)
            if (!std::isfinite(value))
                return false;
        const float x = poses[i]->m[8], z = poses[i]->m[10];
        const float horizontal = std::hypot(x, z);
        if (horizontal < .5f)
            return false; // Do not infer forward from a near-vertical head or pointer.
        headings[i] = {x / horizontal, 0, z / horizontal};
    }
    if (dot(headings[1], headings[2]) < .8660254f)
        return false; // Both pointers should face approximately the same direction (<30 degrees apart).
    const Vec3 average = headings[1] + headings[2];
    float delta = std::atan2(average.x, average.z) - std::atan2(headings[0].x, headings[0].z);
    delta = std::atan2(std::sin(delta), std::cos(delta)) * 57.2957795f;
    if (std::abs(delta) > 30.f)
        return false;
    degrees = delta;
    return true;
}
inline Mat4 seatedTrackingOrigin(const Mat4 &head, float seatYawDegrees = 0) {
    // Remove only the captured yaw; retain live pitch/roll and stereo eye separation.
    const float offset = std::isfinite(seatYawDegrees) ? std::clamp(seatYawDegrees, -30.f, 30.f) : 0;
    return Mat4::translation({head.m[12], head.m[13], head.m[14]}) *
           Mat4::yaw(std::atan2(head.m[8], head.m[10]) + offset * .017453292519943295f);
}
} // namespace rq
