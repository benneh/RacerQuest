// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
namespace rq {
// Scene units, before world scaling and eye tracking.
inline Mat4 followRadarAnchor(Vec3 rig, float yaw, Vec3 localEye) {
    return Mat4::translation(rig) * Mat4::yaw(yaw) * Mat4::translation(localEye * -1.f);
}
// Yaw of a game-space velocity. It falls back to the pod's own heading when slow,
// and never leaves the pod side-on or reversing.
inline float travelYaw(Vec3 velocity, float heading) {
    const float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
    const float weight = std::clamp((speed - 50.f) * .01f, 0.f, 1.f);
    if (!(weight > 0)) return heading;
    const float yaw = std::atan2(-velocity.x, velocity.y) - heading;
    return heading + std::clamp(std::atan2(std::sin(yaw), std::cos(yaw)), -1.f, 1.f) * weight;
}
// Presentation only, in metres. OpenXR applies head tracking afterwards.
class FollowCamera {
    Vec3 target{}, position{}, velocity{};
    float heading = 0;
    int mode = 0;
    bool ready = false;
public:
    struct View { Vec3 position; float yaw; };
    void reset() { ready = false; }
    View update(Vec3 anchor, float yaw, int selected, float dt) {
        selected = std::clamp(selected, 1, 3);
        constexpr float distances[] = {0, 8, 14, 22};
        constexpr float heights[] = {0, 3, 5, 8};
        const float distance = distances[selected];
        const auto desired = [&](float angle) {
            return anchor + Vec3{std::sin(angle) * distance, heights[selected], std::cos(angle) * distance};
        };
        if (!ready || selected != mode || length(anchor - target) > 100.f) {
            heading = yaw;
            target = position = desired(heading);
            velocity = {};
            mode = selected;
            ready = true;
            return {position, heading};
        }
        if (!std::isfinite(dt) || dt <= 0) return {position, heading};
        dt = std::min(dt, .05f);
        const float angle = std::atan2(std::sin(yaw-heading), std::cos(yaw-heading));
        heading += angle * (1.f - std::exp(-dt / .18f));
        const Vec3 next = desired(heading);
        const Vec3 targetVelocity = (next - target) * (1.f / dt);
        // Exact critically damped spring with velocity feed-forward. Changes in
        // speed alter separation, while constant speed has no permanent lag.
        constexpr float rate = 7.f;
        const Vec3 error = position - target;
        const Vec3 relativeVelocity = velocity - targetVelocity;
        const Vec3 c = relativeVelocity + error * rate;
        const float decay = std::exp(-rate * dt);
        position = next + (error + c * dt) * decay;
        velocity = targetVelocity + (relativeVelocity - c * (rate * dt)) * decay;
        target = next;
        const Vec3 lag = position - target;
        const float amount = length(lag), limit = distance * .3f;
        if (amount > limit) {
            const Vec3 normal = lag * (1.f / amount);
            position = target + normal * limit;
            const float outward = dot(velocity - targetVelocity, normal);
            if (outward > 0) velocity = velocity - normal * outward;
        }
        return {position, heading};
    }
};
} // namespace rq
