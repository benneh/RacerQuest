// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller_annotations.hpp"
#include "tilt_steering.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
constexpr float pi = 3.14159265358979323846f;
// Hands on the rim of a real wheel leaning up from flat, turned clockwise.
static std::array<Mat4, 2> rim(float turn, float lean, float radius = .18f, Vec3 centre = {0, -.35f, -.35f}) {
    const float a = turn * pi / 180, l = lean * pi / 180;
    const Vec3 top{0, std::sin(l), -std::cos(l)};
    const Vec3 right = Vec3{std::cos(a), 0, 0} * radius - top * (std::sin(a) * radius);
    return {Mat4::translation(centre - right), Mat4::translation(centre + right)};
}
int main() {
    try {
        std::array<bool, 2> tracked{true, true};
        float value = 9;
        TiltSteering input;
        auto settle = [&](const std::array<Mat4, 2> &poses, float rate = 120, float range = 60, int curve = 0) {
            for (int i = 0; i < int(rate); ++i)
                require(input.update(poses, tracked, 5, range, 1 / rate, value, false, 3, curve), "Wheel sample failed");
            return value;
        };
        for (float rate : {72.f, 90.f, 120.f})
            for (float lean : {0.f, 20.f, 40.f, 65.f, 90.f})
                for (float radius : {.07f, .15f, .3f}) {
                    input.reset();
                    require(std::abs(settle(rim(0, lean, radius), rate)) < .00001f, "Level hands must go straight");
                    require(settle(rim(75, lean, radius), rate) > .99f, "Clockwise must reach full right lock");
                    require(settle(rim(-75, lean, radius), rate) < -.99f, "Anticlockwise must reach full left lock");
                    require(std::abs(settle(rim(30, lean, radius), rate) + settle(rim(-30, lean, radius), rate)) < .0001f,
                            "Left and right must match");
                    require(std::abs(settle(rim(0, lean, radius), rate)) < .00001f, "Returning level must go straight");
                }
        // On the reference lean the response is the exact wheel angle.
        for (float angle : {10.f, 31.5f, 50.f})
            require(std::abs(settle(rim(angle, WheelGrip::leanDegrees)) - (angle - 3) / 57) < .0001f,
                    "Steering does not match the wheel angle");
        const float small = settle(rim(30, 25, .08f));
        require(std::abs(small - settle(rim(30, 25, .32f))) < .0001f, "Small arms must steer the same as long arms");
        require(std::abs(settle(rim(30, 25, .18f, {.2f, -.5f, -.2f})) - small) < .0001f,
                "Moving the whole wheel must not steer");
        require(std::abs(settle(rim(2.5f, 40))) < .00001f, "Small wobble must stay in the dead zone");
        // Wrist angles are free, including while pulling triggers.
        auto twisted = rim(30, 25);
        twisted[0] = twisted[0] * Mat4::yaw(1.1f) * controllerRoll(1.4f);
        twisted[1] = twisted[1] * controllerPitch(-1.2f) * controllerRoll(-.9f);
        require(std::abs(settle(twisted) - small) < .0001f, "Wrist angles must not steer");
        // Resuming mid-pose must neither jump nor become the new centre.
        const auto pointing = rim(-40, 10);
        input.reset();
        require(input.update(pointing, tracked, 5, 60, 1.f / 120, value) && std::abs(value) < .2f,
                "Resume must ease into the held angle");
        require(std::abs(settle(rim(0, 25))) < .00001f, "Resume pose must not become the centre");
        // Overturning, crossing hands and hand-over-hand keep the same lock,
        // then unwind straight back without a stored turn.
        for (float side : {1.f, -1.f}) {
            input.reset();
            settle(rim(0, 25));
            for (float angle = 0; angle <= 270; angle += 2) {
                input.update(rim(side * angle, 25), tracked, 5, 60, 1.f / 120, value);
                require(value * side > -.00001f, "Overturning flipped the steering");
            }
            require(value * side > .99f, "Overturning lost the lock");
            for (float angle = 270; angle >= 0; angle -= 2) {
                input.update(rim(side * angle, 25), tracked, 5, 60, 1.f / 120, value);
                require(value * side > -.00001f, "Unwinding flipped the steering");
            }
            require(std::abs(settle(rim(0, 25))) < .00001f, "Unwinding left the steering turned");
        }
        const float before = settle(rim(30, 25));
        const float held = settle(rim(-120, 25, .02f));
        require(std::abs(held - before) < .0001f, "Hands passing close together must hold the wheel");
        input.reset();
        require(input.update(rim(50, 25, .01f), tracked, 5, 60, .01f, value) && value == 0 && !input.ready(),
                "Hands held together must wait for the wheel to be gripped");
        require(input.update(rim(0, 25), tracked, 5, 60, .01f, value) && input.ready(), "Wheel was not picked up");
        // Left and right controllers picked up in the wrong hands.
        input.reset();
        auto wrong = [&](float angle) {
            auto p = rim(angle, 25);
            std::swap(p[0], p[1]);
            return p;
        };
        require(std::abs(settle(wrong(0))) < .00001f && settle(wrong(75)) > .99f && settle(wrong(-75)) < -.99f,
                "Swapped controllers must still steer the right way");
        // Lost or invalid controllers must never reach the pod.
        for (int hand = 0; hand < 2; ++hand) {
            auto lost = tracked;
            lost[hand] = false;
            require(!input.update(rim(40, 25), lost, 5, 60, .01f, value) && value == 0 && !input.ready(),
                    "The wheel needs both controllers");
            auto bad = rim(40, 25);
            bad[hand].m[13] = std::numeric_limits<float>::quiet_NaN();
            require(!input.update(bad, tracked, 5, 60, .01f, value) && value == 0, "Invalid position reached the pod");
        }
        // Changing mode starts again rather than carrying a wheel angle over.
        settle(rim(60, 25));
        require(input.update(rim(60, 25), tracked, 3, 60, .01f, value) && value == 0, "Mode change kept the wheel angle");
        // The menu demonstration must steer both ways and return, the same for either handedness.
        for (bool leftHanded : {false, true}) {
            WheelGrip wheel;
            auto shown = [&](float phase) {
                const auto poses = controllerGuide(5, phase, 0, leftHanded).poses;
                return wheel.update(poses[0].point({}), poses[1].point({}));
            };
            require(std::abs(shown(0)) < .01f && shown(.25f) > 20 && std::abs(shown(.5f)) < .01f && shown(.75f) < -20,
                    "Wheel demonstration turned the wrong way");
        }
        std::cout << "PASS: wheel steering at flat to upright leans, small and long arms, wrist freedom, "
                     "overturn, close hands, swapped controllers, tracking loss, demonstration, 72/90/120 Hz\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
