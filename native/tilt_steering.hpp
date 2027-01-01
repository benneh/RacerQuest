// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "throttle_steering.hpp"
#include "wheel_steering.hpp"
#include <array>
namespace rq {
// VR input only; this does not alter the original vehicle steering calculation.
// Modes: 0 thumbstick, 1 left bank, 2 right bank, 3 both bank, 4 tip difference,
// 5 wheel held in both hands, 6 a throttle lever for each hand.
// Modes 1-4 receive OpenXR aim poses, whose -Z axis points forward. Mode 5
// receives grip poses in the seat frame, indexed by the physical hand. Mode 6
// goes through updateThrottles().
class TiltSteering {
    std::array<float, 2> neutral{};
    std::array<float, 2> previousBank{};
    bool calibrated = false;
    int calibratedMode = 0;
    float filtered = 0;
    WheelGrip wheel;
    ThrottleLevers levers;

    float respond(float angle, float fullLockDegrees, float dt, float deadZoneDegrees, int responseCurve) {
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
        return filtered;
    }

    // A hand slides only a few centimetres, so HOTAS needs a calmer response
    // than the turning of a wrist: softer near rest, without a sharp end, and a
    // little steadier. Full turn is the same as in every other mode.
    float respondToSlide(float difference, float dt, float deadZoneDegrees, int responseCurve) {
        const float deadZone = std::clamp(deadZoneDegrees, 0.f, 8.f) / 60;
        const float x = std::clamp((std::abs(difference) - deadZone) / (1 - deadZone), 0.f, 1.f);
        const float magnitude = responseCurve == 0 ? x : responseCurve == 1 ? x * (.25f + .75f * x) : x * x * x;
        filtered += (std::copysign(magnitude, difference) - filtered) * (1 - std::exp(-std::min(dt, .05f) / .06f));
        return filtered;
    }

  public:
    // Resume movement smoothly without treating current hand poses as neutral.
    void clearSmoothing() {
        filtered = 0;
    }
    void reset() {
        calibrated = false;
        wheel.reset();
        levers.resume(); // The throttles' resting place outlives a pause.
        clearSmoothing();
    }
    // For a new start: find out again where the hands rest.
    void forgetThrottleRest() {
        levers.forgetRest();
    }
    // The seat has moved under the player: keep both levers where they are set.
    void rebaseThrottles() {
        levers.rebase();
    }
    void restThrottle(unsigned hand) {
        levers.restHere(hand);
    }
    const ThrottleLevers &throttles() const {
        return levers;
    }
    // Hand positions in the seat frame, by physical hand. Returns false once a
    // hand has been missing for a while. `returned` has a bit for each lever
    // that has just come back to full power. `waiting` is the grid countdown.
    bool updateThrottles(const std::array<Vec3, 2> &hands, std::array<bool, 2> tracked, float rangeDegrees, float dt,
                         float &steering, unsigned &returned, float deadZoneDegrees = 3, int responseCurve = 0,
                         bool waiting = false) {
        steering = 0;
        returned = 0;
        if (!std::isfinite(rangeDegrees) || !std::isfinite(dt) || dt < 0 || !std::isfinite(deadZoneDegrees) ||
            responseCurve < 0 || responseCurve > 2)
            return false;
        for (int hand = 0; hand < 2; ++hand)
            tracked[hand] = tracked[hand] && std::isfinite(length(hands[hand]));
        if (calibratedMode != 6) {
            reset();
            forgetThrottleRest();
            calibratedMode = 6;
        }
        returned = levers.update(hands, tracked, ThrottleLevers::travel(rangeDegrees), dt, waiting);
        if (levers.lost()) {
            reset();
            return false;
        }
        calibrated = true;
        // One lever at idle with the other fully forward is full lock, so full
        // power and the tightest turn are available together.
        steering = respondToSlide(levers.difference(), dt, deadZoneDegrees, responseCurve);
        return true;
    }
    bool ready() const {
        return calibrated;
    }
    bool update(const std::array<Mat4, 2> &poses, const std::array<bool, 2> &tracked, int mode,
                float fullLockDegrees, float dt, float &steering, bool centerHeld = false,
                float deadZoneDegrees = 3, int responseCurve = 0) {
        steering = 0;
        if (mode < 1 || mode > 5 || !std::isfinite(fullLockDegrees) || !std::isfinite(dt) || dt < 0 ||
            !std::isfinite(deadZoneDegrees) || responseCurve < 0 || responseCurve > 2)
            return false;
        if (mode == 5) {
            for (int hand = 0; hand < 2; ++hand) {
                const auto &m = poses[hand].m;
                if (!tracked[hand] || !std::isfinite(m[12]) || !std::isfinite(m[13]) || !std::isfinite(m[14])) {
                    reset();
                    return false;
                }
            }
            if (calibratedMode != mode) {
                reset();
                calibratedMode = mode;
            }
            const float angle = wheel.update(poses[0].point({}), poses[1].point({}));
            calibrated = wheel.ready();
            if (!calibrated || centerHeld)
                filtered = 0;
            else
                steering = respond(angle, fullLockDegrees, dt, deadZoneDegrees, responseCurve);
            return true;
        }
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
        steering = respond(angle, fullLockDegrees, dt, deadZoneDegrees, responseCurve);
        return true;
    }
};
} // namespace rq
