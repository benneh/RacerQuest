// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
namespace rq {
// VR adaptation only: keep the last rendered pose while fading out, reveal the
// new route pose under black, then fade in. Live head tracking is applied later.
struct RecoveryView {
    Mat4 oldBody;
    Vec3 oldPosition;
    float oldYaw = 0;
    double elapsed = 0;
    bool active = false;
    void start(Mat4 body, Vec3 position, float yaw) {
        oldBody = body;
        oldPosition = position;
        oldYaw = yaw;
        elapsed = 0;
        active = true;
    }
    void step(double dt) {
        if (!active || !std::isfinite(dt) || dt <= 0 || dt > .05)
            return;
        elapsed += dt;
        if (elapsed >= .75)
            active = false;
    }
    bool holdOldPose() const {
        return active && elapsed < .25;
    }
    float brightness() const {
        if (!active)
            return 1;
        auto ease = [](double t) {
            t = std::clamp(t, 0., 1.);
            return float(t * t * (3 - 2 * t));
        };
        if (elapsed < .15)
            return 1 - ease(elapsed / .15);
        return ease((elapsed - .35) / .4);
    }
};
} // namespace rq
