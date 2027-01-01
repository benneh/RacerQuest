// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_steering.hpp"
#include "throttle_levers.hpp"
#include "tilt_steering.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
static bool near(float a, float b, float e = .002f) {
    return std::abs(a - b) < e;
}
int main() {
    try {
        TiltSteering input;
        const auto &s = input.throttles();
        // Forearms on chair arms: low, close, and not level with each other.
        const Vec3 left{-.27f, -.48f, -.22f}, right{.29f, -.45f, -.31f};
        const std::array<bool, 2> both{true, true};
        const float full = ThrottleLevers::travel(60);
        require(near(full, .07f, 1e-6f) && near(ThrottleLevers::travel(15), .03f, 1e-6f), "Wrong slide length");
        float value = 9;
        unsigned returned = 0;
        // Slides are metres back from where each hand rests.
        const auto hold = [&](float l, float r, float seconds = .5f, float rate = 120, float rise = 0, bool waiting = false) {
            unsigned seen = 0;
            for (int i = 0; i < int(rate * seconds); ++i) {
                require(input.updateThrottles({left + Vec3{0, rise, l}, right + Vec3{0, rise, r}}, both, 60, 1 / rate,
                                              value, returned, 3, 0, waiting), "Throttle sample failed");
                seen |= returned;
            }
            return seen;
        };
        // A new start, as opposed to coming back from a pause.
        const auto begin = [&] {
            input.reset();
            input.forgetThrottleRest();
        };
        for (const float rate : {72.f, 90.f, 120.f}) {
            begin();
            hold(0, 0, 1, rate);
            require(value == 0 && s.throttle() == 1 && !s.braking(), "Resting hands must be straight full power");
            hold(0, full, .5f, rate);
            require(value > .999f && s.throttle() == 1, "Right hand back must turn right at full power");
            require(hold(0, 0, .5f, rate) == 2 && near(value, 0), "Returning to rest did not straighten up");
            hold(full, 0, .5f, rate);
            require(value < -.999f && s.throttle() == 1, "Left hand back must turn left at full power");
            hold(0, 0, .5f, rate);
            hold(0, full * .6f, .3f, rate);
            const float gentle = value;
            hold(0, 0, .5f, rate);
            hold(full * .6f, 0, .3f, rate);
            require(gentle > .3f && gentle < .8f && near(gentle, -value, .01f), "Left and right must match");
            hold(0, 0, .5f, rate);
            hold(full * .7f, full * .7f, .5f, rate);
            require(near(value, 0, .01f) && s.throttle() > .2f && s.throttle() < .7f && !s.braking(), "Both part of the way back must ease off");
            hold(full * 1.6f, full * 1.6f, .5f, rate);
            require(near(value, 0, .01f) && s.braking() && s.throttle() == 0, "Both back must brake in a straight line");
            hold(0, full * 2, .5f, rate);
            require(value > .999f && !s.braking() && s.throttle() == 1, "A full turn must not brake the pod");
        }
        // The default response: soft at first, never sharp, and full at the end.
        {
            float last = 0, steepest = 0;
            for (int i = 0; i <= 20; ++i) {
                TiltSteering fresh;
                const float slide = full * i / 20;
                for (int n = 0; n < 240; ++n) {
                    const Vec3 back{0, 0, n < 120 ? 0 : slide};
                    require(fresh.updateThrottles({left, right + back}, both, 60, 1.f / 120, value, returned, 3, 1), "Default sample failed");
                }
                require(value >= last - 1e-4f, "The default response is not steady");
                if (i == 6) require(value > .01f && value < .06f, "The default response is not soft near rest");
                steepest = std::max(steepest, value - last);
                last = value;
            }
            require(last > .999f && steepest < .12f, "The default response is sharp or misses full turn");
        }
        // The levers as shown for the other steering modes.
        {
            const auto idle = ThrottleLevers::shown(0, false, 0), power = ThrottleLevers::shown(1, false, 0),
                       turning = ThrottleLevers::shown(1, false, 1), other = ThrottleLevers::shown(1, false, -.5f), stop = ThrottleLevers::shown(1, true, 1);
            require(idle[0] == 0 && idle[1] == 0 && power[0] == 1 && power[1] == 1 && turning[0] == 1 && turning[1] == 0 &&
                    other[0] == .5f && other[1] == 1 && stop[0] == -1 && stop[1] == -1, "Shown levers do not match the controls");
        }
        // A long turn stays a turn, and ends where it began.
        begin();
        hold(0, 0, 1);
        hold(0, full, 12);
        require(value > .99f && s.throttle() == 1, "A long turn faded");
        hold(0, 0);
        require(near(value, 0) && s.throttle() == 1, "A long turn moved the resting place");
        // Nothing the hands do moves the resting place: small sags and long
        // reaches forward, for as long as a crash and respawn or far longer.
        begin();
        hold(0, 0, 1);
        const float rests[]{s.lever(0).rest, s.lever(1).rest};
        const auto unmoved = [&] { return s.lever(0).rest == rests[0] && s.lever(1).rest == rests[1]; };
        hold(.009f, .004f, 20);
        require(near(value, 0) && s.throttle() == 1 && unmoved(), "Small sags cost power or moved the resting place");
        hold(.02f, .02f, 20);
        require(near(value, 0) && s.throttle() == 1 && unmoved(), "Both arms sagging cost power or moved the resting place");
        for (const float seconds : {.1f, 3.f, 30.f}) {
            hold(-.08f, -.05f, seconds);
            require(near(value, 0) && s.throttle() == 1 && unmoved(), "Reaching forward moved the resting place");
            hold(0, 0, .5f);
            require(near(value, 0, .001f), "Coming back from a reach forward became a turn");
        }
        // A respawn only clears the smoothing.
        hold(-.06f, .03f, 2.5f);
        input.clearSmoothing();
        hold(0, 0, .5f);
        require(near(value, 0) && unmoved(), "A crash moved the resting place");
        hold(0, full);
        require(value > .99f, "No turn after a crash");
        // Pausing keeps it too, also with the hands elsewhere on the way back.
        input.reset();
        for (int i = 0; i < 60; ++i) {
            hold(.2f - i / 300.f, -.15f + i / 400.f, 1.f / 120);
            require(near(value, 0) && s.throttle() == 1 && !s.braking(), "Returning from a pause steered or braked");
        }
        hold(0, 0, .5f);
        require(near(value, 0) && unmoved(), "A pause moved the resting place");
        hold(full, 0);
        require(value < -.99f && unmoved(), "No turn after a pause");
        // Hands that do not come back stop being waited for.
        input.reset();
        hold(0, full, 1);
        require(near(value, 0), "The wait after a pause ended early");
        hold(0, full, 1.2f);
        require(value > .99f && unmoved(), "The wait after a pause never ended");
        // Raising or lowering a forearm changes nothing; only the slide counts.
        hold(0, 0, 1, 120, .12f);
        require(near(value, 0) && s.throttle() == 1, "Lifting an arm moved a lever");
        // On the grid the hands may move about freely until GO.
        begin();
        hold(0, 0, 2, 120, 0, true);
        hold(.10f, -.05f, 1, 120, 0, true);
        require(value == 0 && s.throttle() == 1, "Settling on the grid moved a lever");
        hold(.10f, -.05f + full, .4f);
        require(value > .99f, "No turn after the grid");
        // Coming back from a menu, the hands are still on their way down.
        begin();
        for (int i = 0; i < 60; ++i) {
            hold(-.2f + i / 300.f, -.15f + i / 400.f, 1.f / 120);
            require(value == 0 && s.throttle() == 1, "Lowering the hands after a menu steered the pod");
        }
        hold(0, 0, .5f);
        hold(0, full, .4f);
        require(value > .99f, "No turn after a menu");
        // Setting the resting place by hand.
        input.restThrottle(1);
        hold(0, full);
        require(near(value, 0) && s.throttle() == 1, "The grip did not set the resting place");
        // Recentring keeps both settings.
        begin();
        hold(0, 0, 1);
        hold(0, full * .6f, .2f);
        const float before = value;
        input.rebaseThrottles();
        const Vec3 moved{.3f, .1f, -.2f};
        for (int i = 0; i < 24; ++i)
            require(input.updateThrottles({left + moved, right + moved}, both, 60, 1.f / 90, value, returned, 3, 0), "Recentred sample failed");
        require(near(value, before, .02f), "Recentring moved the levers");
        // A hand the headset loses leaves its lever set, and the resting place too.
        const float kept = s.lever(1).rest;
        const Vec3 nowhere{0, 0, std::numeric_limits<float>::quiet_NaN()};
        for (int i = 0; i < 60; ++i)
            require(input.updateThrottles({left + moved, nowhere}, both, 60, 1.f / 90, value, returned, 3, 0), "A brief loss paused the race");
        require(near(value, before, .02f), "A lost hand moved its lever");
        for (int i = 0; i < 60; ++i)
            require(input.updateThrottles({left + moved, right + moved + Vec3{0, 0, -.1f}}, both, 60, 1.f / 90, value, returned, 3, 0), "Returning hand failed");
        require(near(value, 0) && s.lever(1).rest == kept, "A returning hand moved the resting place");
        bool paused = false;
        for (int i = 0; i < 120 && !paused; ++i)
            paused = !input.updateThrottles({left, right}, {true, false}, 60, 1.f / 90, value, returned, 3, 0);
        require(paused && value == 0, "A missing controller must pause");
        require(input.updateThrottles({left, right}, both, 60, 1.f / 90, value, returned, 3, 0) && s.lever(1).rest == kept,
                "Losing a controller moved the resting place or paused again");
        // Air brakes: the trailing side opens, both open when braking.
        begin();
        hold(0, 0, 1);
        require(s.airBrakes()[0] == 0 && s.airBrakes()[1] == 0, "Air brakes open at full power");
        hold(0, full);
        require(s.airBrakes()[0] == 0 && near(s.airBrakes()[1], 1), "Right air brake did not follow its lever");
        PodSteeringState state;
        PodSteeringInput pod;
        pod.airBrakes = s.airBrakes();
        PodSteeringPose pose;
        for (int i = 0; i < 240; ++i)
            mergePodSteeringPose(pose, updateOriginalPodSteering(state, pod, 1. / 120));
        require(state.angles[2] > 29 && state.angles[4] > 29 && std::abs(state.angles[3]) < .5f && std::abs(state.angles[5]) < .5f,
                "Wrong engine opened its air brakes");
        hold(full * 2, full * 2);
        require(near(s.airBrakes()[0], 1) && near(s.airBrakes()[1], 1), "Braking did not open both air brakes");
        // The drawn levers.
        std::array<size_t, 2> size{};
        for (unsigned hand = 0; hand < 2; ++hand) {
            for (const auto &mesh : {throttleLeverMesh(hand), throttleConsoleMesh(hand)}) {
                require(!mesh.indices.empty() && mesh.indices.size() % 3 == 0 && mesh.lit, "Lever has no shape");
                for (const auto index : mesh.indices)
                    require(index < mesh.vertices.size(), "Bad lever index");
                for (const auto &v : mesh.vertices)
                    require(near(length(v.normal), 1) && length(v.p) < .35f, "Bad lever vertex");
                size[hand] += mesh.indices.size() / 3;
            }
            // An unknown pod: a console beside the seat, facing forward (+Y in the game).
            PodModel plain;
            plain.seatedEye = {0, -1, 2};
            const auto mount = throttleMount(plain, 1);
            const auto metres = [&](float setting) {
                const Vec3 grip = throttleLeverPose(mount, hand, setting).point({0, throttle_model::gripHeight, 0});
                return (grip - gameToVR(plain.seatedEye + Vec3{0, 0, plain.seatLift})) * drivingRenderScale;
            };
            const Vec3 middle = metres(0), ahead = metres(1), behind = metres(-1);
            require(mount.console && ahead.z < middle.z - .08f && behind.z > middle.z + .08f && near(ahead.x, middle.x),
                    "The drawn lever does not swing forward and back");
            require((middle.x > 0) == (hand == 1) && ahead.z > -.75f && behind.z < -.3f && middle.y < -.25f, "The drawn lever is out of place");
            // The bullet end points outwards on both sides.
            float outward = 0;
            for (const auto &v : throttleLeverMesh(hand).vertices)
                outward = std::max(outward, hand ? v.p.x : -v.p.x);
            require(near(outward, .075f), "The lever is not mirrored");
        }
        std::cout << "PASS HOTAS throttles: full power at rest, turning, easing off, braking, long turns, fixed resting place through crashes, reaches, pauses and lost hands, grid, set rest, recentring, tracking loss, air brakes, drawn levers triangles="
                  << size[0] << ',' << size[1] << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
