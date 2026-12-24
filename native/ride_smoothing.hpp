// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "pod_view.hpp"
namespace rq {
// Presentation-only vertical suspension. Its input is the seated eye anchor,
// before OpenXR tracking is applied. The same offset moves the whole rendered
// pod, keeping the dashboard and seat together. Physics and yaw are untouched.
class RideSmoothing {
    double target = 0, height = 0, velocity = 0, previousHeight = 0;

  public:
    void reset(float eyeHeight) {
        target = height = previousHeight = double(eyeHeight) * 100;
        velocity = 0;
    }
    void step(float eyeHeight, double dt, int strength) {
        if (!std::isfinite(dt) || dt <= 0 || dt > .05 || !std::isfinite(eyeHeight))
            return;
        previousHeight = height;
        double next = double(eyeHeight) * 100;
        if (strength <= 0) {
            height = target = next;
            velocity = 0;
            return;
        }
        const double rates[] = {0, 32, 18, 12};
        double rate = rates[std::clamp(strength, 1, 3)];
        double targetVelocity = (next - target) / dt;
        // Exact critically damped error integration for a linearly moving
        // target. Velocity feed-forward avoids persistent lag on a long hill.
        double error = height - target;
        double relativeVelocity = velocity - targetVelocity;
        double c = relativeVelocity + rate * error;
        double decay = std::exp(-rate * dt);
        height = next + (error + c * dt) * decay;
        velocity = targetVelocity + (relativeVelocity - rate * c * dt) * decay;
        target = next;
    }
    float interpolatedHeight(float blend) const {
        return float((previousHeight + (height - previousHeight) * std::clamp(blend, 0.f, 1.f)) * .01);
    }
    Mat4 apply(Mat4 body, PodVisualOffsets offsets, Vec3 eye, float blend, float lift = .4f) const {
        body.m[13] += interpolatedHeight(blend) - seatedViewPosition(body, offsets, eye, lift).y;
        return body;
    }
};
} // namespace rq
