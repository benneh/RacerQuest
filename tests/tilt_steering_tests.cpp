// SPDX-License-Identifier: AGPL-3.0-or-later
#include "tilt_steering.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
static Mat4 roll(float degrees) {
    Mat4 m;
    float a = degrees * 3.14159265358979323846f / 180;
    m.m[0] = m.m[5] = std::cos(a);
    m.m[1] = std::sin(a);
    m.m[4] = -m.m[1];
    return m;
}
static Mat4 pitch(float degrees) {
    Mat4 m;
    float a = degrees * 3.14159265358979323846f / 180;
    m.m[5] = m.m[10] = std::cos(a);
    m.m[6] = std::sin(a);
    m.m[9] = -m.m[6];
    return m;
}
int main() {
    try {
        const std::array<Mat4, 2> neutral{
            Mat4::translation({-.3f, 1, .2f}) * Mat4::yaw(.7f) * pitch(25) * roll(12),
            Mat4::translation({.3f, 1.1f, .1f}) * Mat4::yaw(-.8f) * pitch(35) * roll(-16)};
        auto banked = [&](int hand, float delta) {
            return Mat4::yaw(hand ? -.8f : .7f) * pitch(hand ? 35.f : 25.f) *
                   roll((hand ? -16.f : 12.f) + delta);
        };
        std::array<bool, 2> tracked{true, true};
        float value = 9;
        for (int mode = 1; mode <= 3; ++mode) {
            for (float rate : {72.f, 90.f, 120.f}) {
                TiltSteering input;
                require(input.update(neutral, tracked, mode, 30, 1 / rate, value) && value == 0,
                        "Comfortable poses must calibrate to zero");
                auto poses = neutral;
                for (int hand = 0; hand < 2; ++hand)
                    poses[hand] = banked(hand, -30);
                for (int i = 0; i < int(rate); ++i)
                    require(input.update(poses, tracked, mode, 30, 1 / rate, value), "Tracked tilt failed");
                require(value > .999f, "Clockwise tilt must steer right at all display rates");
                for (int hand = 0; hand < 2; ++hand)
                    poses[hand] = banked(hand, 30);
                for (int i = 0; i < int(rate); ++i)
                    input.update(poses, tracked, mode, 30, 1 / rate, value);
                require(value < -.999f, "Anticlockwise tilt must steer left");
                input.reset();
                require(input.update(poses, tracked, mode, 30, 1 / rate, value) && value == 0,
                        "Reset must use the current comfortable angle without a steering jump");
            }
        }
        TiltSteering input;
        auto sample = [&](Mat4 left, Mat4 right, int mode, float range = 30) {
            input.reset();
            input.update(neutral, tracked, mode, range, 1.f / 120, value);
            for (int i = 0; i < 120; ++i)
                require(input.update({left, right}, tracked, mode, range, 1.f / 120, value), "Sample failed");
            return value;
        };
        require(std::abs(sample(banked(0, 2), banked(1, -2), 1)) < .00001f,
                "Small hand tremor must remain in the dead zone");
        require(std::abs(sample(banked(0, 20), banked(1, -20), 3)) < .00001f,
                "Two hands must average opposing roll");
        require(sample(banked(0, -30), banked(1, 30), 1) > .999f &&
                    sample(banked(0, -30), banked(1, 30), 2) < -.999f,
                "One-handed modes must ignore the unused hand");
        require(std::abs(sample(Mat4::yaw(.8f) * neutral[0], Mat4::yaw(-.8f) * pitch(70) * roll(-16), 3)) < .00001f,
                "Pure pitch or yaw must not steer");
        require(std::abs(sample(neutral[0] * Mat4::translation({2, -1, 3}), neutral[1], 1)) < .00001f,
                "Hand translation must not steer");
        require(std::abs(sample(banked(0, -16.5f), neutral[1], 1) - .5f) < .00001f,
                "Half lock does not match the dead-zone-adjusted angle");
        require(sample(banked(0, -20), neutral[1], 1, 15) > .999f &&
                    sample(banked(0, -20), neutral[1], 1, 60) < .3f,
                "Tilt range must adjust sensitivity");
        tracked[0] = false;
        require(!input.update(neutral, tracked, 1, 30, .01f, value) && value == 0 && !input.ready(),
                "Lost active hand must invalidate steering");
        require(input.update(neutral, tracked, 2, 30, .01f, value), "Unused hand must not block steering");
        tracked[0] = true;
        auto bad = neutral;
        bad[1].m[12] = std::numeric_limits<float>::quiet_NaN();
        require(input.update(bad, tracked, 2, 30, .01f, value) && std::isfinite(value),
                "Orientation-only tracking must ignore invalid translation");
        bad[1].m[0] = std::numeric_limits<float>::quiet_NaN();
        require(!input.update(bad, tracked, 2, 30, .01f, value) && value == 0,
                "Invalid orientation must not reach vehicle physics");
        input.reset();
        input.update(neutral, tracked, 1, 30, .01f, value);
        require(input.update({Mat4::yaw(.7f) * pitch(205) * roll(12), neutral[1]}, tracked, 1, 30, .01f, value) &&
                    std::abs(value) < .00001f,
                "Pitching backward must not introduce steering");
        // Regression for the headset report: tilting either controller upward
        // while its heading changes must not create an asymmetric wheel input.
        for (int hand = 0; hand < 2; ++hand) {
            for (float yaw : {-.9f, -.3f, 0.f, .3f, .9f}) {
                for (float raised : {45.f, 70.f, 89.f, 90.f, 100.f}) {
                    auto poses = neutral;
                    poses[hand] = Mat4::yaw(yaw) * pitch(raised) * roll(hand ? -16.f : 12.f);
                    require(std::abs(sample(poses[0], poses[1], 3)) < .00001f,
                            "Raised/yawed controller introduced a two-hand steering bias");
                }
            }
        }
        for (float wheel : {-30.f, -15.f, 0.f, 15.f, 30.f}) {
            float a = sample(banked(0, wheel), banked(1, 0), 3);
            float b = sample(banked(0, 0), banked(1, -wheel), 3);
            require(std::abs(a + b) < .00001f, "Mirrored hand input is not symmetric");
        }
        // Turning the wrists to steer remains effective with differing pitch:
        // arbitrary world headings, one hand raised, the other pointed down.
        for (float wheel : {-25.f, 25.f}) {
            float expected = std::copysign((std::abs(wheel) - 3) / 27, -wheel);
            auto left = Mat4::yaw(1.5f) * pitch(70) * roll(12 + wheel);
            auto right = Mat4::yaw(-2.f) * pitch(-60) * roll(-16 + wheel);
            require(std::abs(sample(left, right, 3) - expected) < .00001f,
                    "Wheel input changed with hand heading/pitch");
        }
        // A straight-up pointer has no gravity-defined roll. Passing through
        // that pose must retain the prior bank instead of jumping to full lock.
        input.reset();
        input.update({pitch(80)*roll(15),pitch(0)},tracked,1,30,.01f,value);
        for (float elevation : {85.f,89.f,90.f,91.f,95.f,100.f,90.f,80.f}) {
            input.update({pitch(elevation)*roll(15),pitch(0)},tracked,1,30,.01f,value);
            require(std::abs(value)<.00001f,"Crossing vertical produced a steering jump");
        }
        // Normal wrist movement across the angle seam must use the short turn.
        input.reset();
        input.update({roll(179),Mat4{}},tracked,1,30,.01f,value);
        for(int i=0;i<120;++i) input.update({roll(-176),Mat4{}},tracked,1,30,1.f/120,value);
        require(std::abs(value+2.f/27)<.00001f,"Wrist twist jumped across the angle seam");
        input.reset();
        for (int i = 0; i < 40; ++i) {
            auto held = std::array<Mat4, 2>{banked(0, float(i)), banked(1, -float(i))};
            require(input.update(held, tracked, 3, 30, 1.f / 120, value, true) && value == 0,
                    "Held center must follow relaxed hands without steering");
        }
        require(input.update({banked(0, 39), banked(1, -39)}, tracked, 3, 30, 1.f / 120, value) && value == 0,
                "Releasing center must not retain a steering offset");
        // User-requested pointer-tip differential. Local -Z is aim forward;
        // raising a right tip steers left, while throttle stays outside this adapter.
        for (float rate : {72.f, 90.f, 120.f}) {
            auto pointer = [&](float elevation, float heading, float twist) {
                return Mat4::yaw(heading) * pitch(elevation) * roll(twist);
            };
            std::array<Mat4, 2> level{pointer(4, -.6f, 20), pointer(-3, .7f, -15)};
            auto tips = [&](float left, float right) {
                return std::array<Mat4, 2>{pointer(4 + left, -.6f, 20), pointer(-3 + right, .7f, -15)};
            };
            auto tipSample = [&](std::array<Mat4, 2> poses) {
                input.reset();
                require(input.update(level, tracked, 4, 30, 1 / rate, value) && value == 0,
                        "Tip mode did not calibrate flat pointers");
                for (int i = 0; i < int(rate); ++i)
                    require(input.update(poses, tracked, 4, 30, 1 / rate, value), "Tip sample failed");
                return value;
            };
            require(tipSample(tips(0, 30)) < -.999f && tipSample(tips(30, 0)) > .999f,
                    "One raised tip must reach full opposite steering at 30 degrees");
            require(tipSample(tips(-15, 15)) < -.999f && tipSample(tips(15, -15)) > .999f,
                    "Split tip difference must use the whole range without averaging");
            require(std::abs(tipSample(tips(40, 40))) < .00001f &&
                        std::abs(tipSample(tips(60, 60))) < .00001f,
                    "Raising both tips equally must stay straight");
            require(std::abs(tipSample(tips(16.5f, 0)) - .5f) < .00001f, "Tip half-lock response incorrect");
            require(std::abs(tipSample(tips(2, 0))) < .00001f, "Small tip difference must stay in dead zone");
            require(std::abs(tipSample({pointer(4, 2.f, -65), pointer(-3, -2.f, 75)})) < .00001f,
                    "Pointer heading or wrist twist introduced steering");
            auto raised = tips(45, 10);
            require(input.update(raised, tracked, 4, 30, 1 / rate, value, true) && value == 0 &&
                        input.update(raised, tracked, 4, 30, 1 / rate, value) && value == 0,
                    "Tip recenter held/released introduced steering");
            for (int hand = 0; hand < 2; ++hand) {
                auto lost = tracked;
                lost[hand] = false;
                require(!input.update(raised, lost, 4, 30, 1 / rate, value) && value == 0,
                        "Tip mode must require both tracked pointers");
            }
        }
        // Crash recovery clears the response filter, not calibration. Keep an
        // unequal pose through repeated releases, then return to the old neutral.
        for (float rate : {72.f, 90.f, 120.f}) {
            for (int hand = 0; hand < 2; ++hand) {
                input.reset();
                std::array<Mat4, 2> flat{pitch(5), pitch(-4)};
                require(input.update(flat, tracked, 4, 60, 1 / rate, value, false, 3, 1),
                        "Recovery calibration setup failed");
                auto raised = flat;
                raised[hand] = pitch(hand == 0 ? 65 : 56);
                for (int crash = 0; crash < 3; ++crash) {
                    for (int frame = 0; frame < int(rate * 2.5f); ++frame)
                        input.update(raised, tracked, 4, 60, 1 / rate, value, false, 3, 1);
                    input.clearSmoothing(); // Same operation used at RECOVERY_RELEASE.
                    for (int frame = 0; frame < int(rate); ++frame)
                        input.update(raised, tracked, 4, 60, 1 / rate, value, false, 3, 1);
                    require(hand == 0 ? value > .999f : value < -.999f,
                            "Recovery adopted the unequal hand pose as neutral");
                    for (int frame = 0; frame < int(rate); ++frame)
                        input.update(flat, tracked, 4, 60, 1 / rate, value, false, 3, 1);
                    require(std::abs(value) < .00001f,
                            "Returning hands to pre-crash neutral introduced a steering bias");
                }
                input.update(raised, tracked, 4, 60, 1 / rate, value, true, 3, 1);
                input.update(raised, tracked, 4, 60, 1 / rate, value, false, 3, 1);
                require(value == 0, "Deliberate steering calibration stopped working after recovery");
            }
        }
        // Exercise the requested 60-degree range through actual aim poses, not
        // just the curve formula. Golden quarter-step values cover all presets.
        constexpr float expectedResponse[3][5] = {
            {0, .25f, .5f, .75f, 1}, {0, .1328125f, .3125f, .5859375f, 1}, {0, .015625f, .125f, .421875f, 1}};
        for (float rate : {72.f, 90.f, 120.f}) {
            for (float range : {15.f, 60.f}) {
                for (float deadZone : {0.f, 3.f, 8.f}) {
                    for (int curve = 0; curve <= 2; ++curve) {
                        auto response = [&](float left, float right) {
                            input.reset();
                            require(input.update({Mat4{}, Mat4{}}, tracked, 4, range, 1 / rate, value, false,
                                                 deadZone, curve),
                                    "Curve calibration failed");
                            for (int i = 0; i < int(rate); ++i)
                                require(input.update({pitch(left), pitch(right)}, tracked, 4, range, 1 / rate,
                                                     value, false, deadZone, curve),
                                        "Curve pose sample failed");
                            return value;
                        };
                        require(std::abs(response(deadZone * .9f, 0)) < .00001f,
                                "Configured dead zone must suppress small tip motion");
                        for (int step = 0; step <= 4; ++step) {
                            float angle = deadZone + (range - deadZone) * (step * .25f);
                            float expected = expectedResponse[curve][step];
                            require(std::abs(response(angle, 0) - expected) < .00001f &&
                                        std::abs(response(0, angle) + expected) < .00001f,
                                    "Curve must match golden response equally in both directions");
                            require(std::abs(response(angle * .5f, -angle * .5f) - expected) < .00001f,
                                    "Split tip poses must retain the same curve response");
                        }
                        require(response(range + 5, 0) > .999f && response(0, range + 5) < -.999f,
                                "All curves must saturate at the configured full-lock angle");
                        require(std::abs(response(60, 60)) < .00001f,
                                "Equal raised tips must stay straight with every curve");
                        float previous = -1;
                        for (int angle = 0; angle <= int(range); ++angle) {
                            float next = response(float(angle), 0);
                            require(next >= previous && next >= 0 && next <= 1,
                                    "Curve must be monotone and bounded across the full range");
                            previous = next;
                        }
                        require(input.update({pitch(40), pitch(10)}, tracked, 4, range, 1 / rate, value, true,
                                             deadZone, curve) &&
                                    value == 0 &&
                                    input.update({pitch(40), pitch(10)}, tracked, 4, range, 1 / rate, value,
                                                 false, deadZone, curve) &&
                                    value == 0,
                                "Curve calibration must clear prior steering");
                    }
                }
            }
        }
        require(!input.update(neutral, tracked, 4, 60, .01f, value, false,
                              std::numeric_limits<float>::quiet_NaN(), 1) &&
                    value == 0,
                "Invalid dead zone must not reach physics");
        require(!input.update(neutral, tracked, 4, 60, .01f, value, false, 3, 3) && value == 0,
                "Invalid curve preset must not reach physics");
        std::cout << "PASS: calibration retained through repeated recovery releases, explicit recenter; "
                     "linear/progressive/strong curves, configurable dead zone, 15/60-degree "
                     "full lock, monotone symmetric response; tip-difference full/half lock, equal raises, "
                     "twist/yaw rejection; "
                     "raised/yawed bank neutrality, mirrored symmetry, held calibration, direction, "
                     "modes, sensitivity, tracking loss and "
                     "72/90/120 Hz\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
