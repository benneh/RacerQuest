// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
namespace rq {
// VR input only; this does not alter the original vehicle steering calculation.
// Modes: 0 thumbstick, 1 left bank, 2 right bank, 3 both bank, 4 tip difference.
// All motion modes receive OpenXR aim poses, whose -Z axis points forward.
class TiltSteering {
    std::array<float, 2> neutral{};
    std::array<float, 2> previousBank{};
    bool calibrated = false;
    int calibratedMode = 0;
    float filtered = 0;

  public:
    // Resume movement smoothly without treating current hand poses as neutral.
    void clearSmoothing() {
        filtered = 0;
    }
    void reset() {
        calibrated = false;
        clearSmoothing();
    }
    bool ready() const {
        return calibrated;
    }
    bool update(const std::array<Mat4, 2> &poses, const std::array<bool, 2> &tracked, int mode,
                float fullLockDegrees, float dt, float &steering, bool centerHeld = false,
                float deadZoneDegrees = 3, int responseCurve = 0) {
        steering = 0;
        if (mode < 1 || mode > 4 || !std::isfinite(fullLockDegrees) || !std::isfinite(dt) || dt < 0 ||
            !std::isfinite(deadZoneDegrees) || responseCurve < 0 || responseCurve > 2)
            return false;
        std::array<float, 2> bank{};
        for (int hand = 0; hand < 2; ++hand) {
            if (mode != 4 && !(mode & (1 << hand)))
                continue;
            if (!tracked[hand]) {
                reset();
                return false;
            }
            for (int column = 0; column < 3; ++column)
                for (int row = 0; row < 3; ++row)
                    if (!std::isfinite(poses[hand].m[column * 4 + row])) {
                        reset();
                        return false;
                    }
            const auto &m = poses[hand].m;
            if (mode == 4) {
                // Tip elevation ignores twisting around the pointing axis.
                bank[hand] = std::atan2(-m[9], std::hypot(m[8],m[10])) * (180.f / 3.14159265358979323846f);
            } else {
                // Project gravity into the aim-local XY plane. Using both
                // lateral and up components cancels pointer elevation, so a
                // gun-style wrist twist has the same range when held higher.
                const bool continuing=calibrated && calibratedMode==mode;
                const float projection=std::hypot(m[1],m[5]);
                const float roll=std::atan2(-m[1],m[5]) * (180.f / 3.14159265358979323846f);
                bank[hand]=roll;
                if (continuing) {
                    // Gravity cannot define roll when pointing straight up or
                    // down. Hold the last value there and keep its continuous
                    // branch across the pole and the +/-180-degree seam.
                    bank[hand]=previousBank[hand];
                    if (projection>.02f)
                        bank[hand]+=std::remainder(roll-previousBank[hand],180.f);
                }
            }
        }
        previousBank=bank;
        if (!calibrated || calibratedMode != mode || centerHeld) {
            neutral = bank;
            calibrated = true;
            calibratedMode = mode;
            filtered = 0;
            return true;
        }
        float angle = 0;
        int count = 0;
        for (int hand = 0; hand < 2; ++hand) {
            if (mode != 4 && !(mode & (1 << hand)))
                continue;
            const float delta=mode==4 ? bank[hand]-neutral[hand] : std::remainder(bank[hand]-neutral[hand],360.f);
            angle += delta * (mode == 4 && hand == 1 ? -1.f : 1.f);
            ++count;
        }
        // Differential tip control is not averaged: a 30-degree difference
        // reaches full lock at range 30, even when one hand stays flat.
        if (mode != 4)
            angle /= count;
        float deadZone = std::clamp(deadZoneDegrees, 0.f, 8.f);
        float range = std::clamp(fullLockDegrees, 15.f, 60.f);
        float magnitude = std::clamp((std::abs(angle) - deadZone) / (range - deadZone), 0.f, 1.f);
        // Blend linear and cubic response after the dead zone. All presets are
        // continuous, symmetric and monotone, with the same full-lock angle.
        // Progressive has half the center gain and twice the outer gain;
        // strong uses a cubic throughout. Neither boosts the maximum turn rate.
        float curve = responseCurve * .5f;
        magnitude *= (1 - curve) + curve * magnitude * magnitude;
        float target = std::copysign(magnitude, angle);
        float blend = 1 - std::exp(-std::min(dt, .05f) / .04f);
        filtered += (target - filtered) * blend;
        steering = filtered;
        return true;
    }
};
} // namespace rq
