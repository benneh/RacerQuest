// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_animation.hpp"
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
std::istream &operator>>(std::istream &in, Mat4 &m) {
    for (auto &v : m.m)
        in >> v;
    return in;
}
std::istream &operator>>(std::istream &in, PodPoseState &s) {
    in >> s.historyIndex;
    for (auto &m : s.history)
        in >> m;
    in >> s.springPosition >> s.springVelocity >> s.gravityProjection >> s.cockpitBob;
    for (auto &v : s.wobble.phase)
        in >> v;
    return in >> s.wobble.amplitude >> s.wobble.tilt >> s.wobble.engineSpin >> s.wobble.cockpitSpin >>
           s.wobble.spinRate;
}
void guards() {
    PodPoseState state;
    PodPoseInput input;
    std::array<Mat4, 5> parts;
    state.historyIndex = 18;
    state.springPosition = {1, 2, 3};
    parts[2].m[12] = 7;
    input.motion.detailed = false;
    updateOriginalPodPose(state, parts, input, .01);
    if (state.historyIndex != 18 || state.springPosition.x != 1 || parts[2].m[12] != 7)
        throw std::runtime_error("Missing detailed model mutated pose state");
    input.motion.detailed = true;
    auto rejects = [&](double dt) {
        const auto oldIndex = state.historyIndex;
        try {
            updateOriginalPodPose(state, parts, input, dt);
        } catch (const std::runtime_error &) {
            if (state.historyIndex != oldIndex || state.springPosition.x != 1 || parts[2].m[12] != 7)
                throw std::runtime_error("Invalid pose input partially mutated state");
            return;
        }
        throw std::runtime_error("Invalid pose input accepted");
    };
    rejects(.01);
    state.historyIndex = 0;
    rejects(std::numeric_limits<double>::quiet_NaN());
    rejects(std::numeric_limits<double>::infinity());
    input.motion.present[3] = true;
    input.motion.present[0] = false;
    rejects(.01);
}
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("pod_pose_tests fixture");
        guards();
        for (unsigned continuous = 0; continuous < 2; ++continuous) {
            std::ifstream in(argv[1]);
            PodPoseState carriedState;
            std::array<Mat4, 5> carriedParts;
            PodPoseInput input;
            unsigned count = 0, failures = 0;
            float maxMatrix = 0, maxSpring = 0, maxWobble = 0;
            while (in >> input.motion.flags0 >> input.motion.flags1 >> input.motion.speed >>
                   input.motion.pitch >> input.motion.bank) {
                in >> input.motion.wallVelocity >> input.motion.podVelocity >> input.motion.sharedBody;
                for (auto &present : input.motion.present)
                    in >> present;
                in >> input.body >> input.gravity >> input.cockpitOffset >> input.rightEngineOffset >>
                    input.secondaryOffset >> input.cockpitAdjustment >> input.rightEngineAdjustment >>
                    input.leftEngineAdjustment >> input.groundHeight >> input.lodDistance;
                double dt;
                bool recovery;
                PodPoseState actual, expected;
                std::array<Mat4, 5> parts, expectedParts;
                in >> dt >> recovery >> actual;
                for (auto &p : parts)
                    in >> p;
                in >> expected;
                for (auto &p : expectedParts)
                    in >> p;
                if (!in)
                    throw std::runtime_error("Truncated pod pose fixture");
                if (continuous && count % 12) {
                    actual = carriedState;
                    parts = carriedParts;
                }
                if (recovery)
                    resetOriginalPodPoseAfterRecovery(actual);
                updateOriginalPodPose(actual, parts, input, dt);
                carriedState = actual;
                carriedParts = parts;
                bool mismatch = actual.historyIndex != expected.historyIndex;
                auto compare = [&](float a, float b, float &maximum, const char *field) {
                    const float error = std::abs(a - b);
                    maximum = std::max(maximum, error);
                    if (!std::isfinite(error) || error > .0002f) {
                        if (!mismatch && failures < 12)
                            std::cerr << "case=" << count << " field=" << field << " actual=" << a
                                      << " expected=" << b << '\n';
                        mismatch = true;
                    }
                };
                for (unsigned h = 0; h < 18; ++h)
                    for (unsigned i = 0; i < 16; ++i)
                        if (actual.history[h].m[i] != expected.history[h].m[i])
                            mismatch = true;
                auto vector = [&](Vec3 a, Vec3 b) {
                    compare(a.x, b.x, maxSpring, "spring.x");
                    compare(a.y, b.y, maxSpring, "spring.y");
                    compare(a.z, b.z, maxSpring, "spring.z");
                };
                vector(actual.springPosition, expected.springPosition);
                vector(actual.springVelocity, expected.springVelocity);
                compare(actual.gravityProjection, expected.gravityProjection, maxSpring, "gravity");
                compare(actual.cockpitBob, expected.cockpitBob, maxSpring, "bob");
                for (unsigned i = 0; i < 4; ++i)
                    compare(actual.wobble.phase[i], expected.wobble.phase[i], maxWobble, "phase");
                compare(actual.wobble.amplitude, expected.wobble.amplitude, maxWobble, "amplitude");
                compare(actual.wobble.tilt, expected.wobble.tilt, maxWobble, "tilt");
                compare(actual.wobble.engineSpin, expected.wobble.engineSpin, maxWobble, "engineSpin");
                compare(actual.wobble.cockpitSpin, expected.wobble.cockpitSpin, maxWobble, "cockpitSpin");
                compare(actual.wobble.spinRate, expected.wobble.spinRate, maxWobble, "spinRate");
                for (unsigned p = 0; p < 5; ++p)
                    for (unsigned i = 0; i < 16; ++i)
                        compare(parts[p].m[i], expectedParts[p].m[i], maxMatrix, "matrix");
                if (mismatch)
                    ++failures;
                ++count;
            }
            if (count != 2760 || failures)
                throw std::runtime_error(std::to_string(failures) + " pod pose mismatches in " +
                                         std::to_string(count));
            std::cout << "PASS " << (continuous ? "continuous " : "independent ") << count
                      << " original detailed pod pose cases; history exact; matrix error=" << maxMatrix
                      << " spring error=" << maxSpring << " wobble error=" << maxWobble << '\n';
        }
        // The cockpit must trail a turning pod by the same angle as the original
        // does at 30 frames a second, whatever the headset's rate.
        auto lag = [](float reference, int hz) {
            PodPoseState state;
            state.referenceRate = reference;
            PodPoseInput input;
            input.motion.flags0 = 2;
            input.motion.speed = 500;
            input.motion.present = {{false, false, true, false, false}};
            input.cockpitOffset = {0, -10, 0};
            std::array<Mat4, 5> parts;
            float heading = 0;
            for (int n = 0; n < hz * 2; ++n) {
                heading += 1.0471976f / hz;
                input.body = {};
                input.body.m[0] = input.body.m[5] = std::cos(heading);
                input.body.m[1] = std::sin(heading);
                input.body.m[4] = -input.body.m[1];
                updateOriginalPodPose(state, parts, input, 1. / hz);
            }
            const float difference = heading - std::atan2(-parts[2].m[4], parts[2].m[5]);
            return std::atan2(std::sin(difference), std::cos(difference)) * 57.29578f;
        };
        const float original = lag(0, 30), before = lag(0, 120);
        for (int hz : {30, 72, 90, 120})
            if (std::abs(lag(30, hz) - original) > .3f)
                throw std::runtime_error("Cockpit sway depends on the display rate");
        std::cout << "PASS cockpit trails a 60 degree/s turn by " << original
                  << " degrees at every display rate; uncorrected at 120 Hz: " << before << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
