// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_animation.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
std::istream &operator>>(std::istream &in, EngineAnimationState &s) {
    for (auto &v : s.phase)
        in >> v;
    return in >> s.amplitude >> s.tilt >> s.engineSpin >> s.cockpitSpin >> s.spinRate;
}
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("engine_animation_tests fixture");
        std::ifstream in(argv[1]);
        unsigned count = 0, failures = 0;
        float maxMatrix = 0, maxState = 0;
        EngineAnimationInput input;
        while (in >> input.flags0 >> input.flags1 >> input.speed >> input.pitch >> input.bank) {
            in >> input.wallVelocity >> input.podVelocity >> input.bodyPosition >> input.cockpitOffsetY >>
                input.detailed >> input.sharedBody;
            for (auto &present : input.present)
                in >> present;
            double dt;
            EngineAnimationState actual, expected;
            std::array<Mat4, 5> parts, expectedParts;
            in >> dt >> actual;
            for (auto &part : parts)
                for (auto &v : part.m)
                    in >> v;
            in >> expected;
            for (auto &part : expectedParts)
                for (auto &v : part.m)
                    in >> v;
            if (!in)
                throw std::runtime_error("Truncated engine animation fixture");
            updateOriginalEngineWobble(actual, parts, input, dt);
            bool mismatch = false;
            auto compare = [&](float a, float b, float &maximum) {
                const auto error = std::abs(a - b);
                maximum = std::max(maximum, error);
                mismatch |= !std::isfinite(error) || error > .0001f;
            };
            for (unsigned i = 0; i < 4; ++i)
                compare(actual.phase[i], expected.phase[i], maxState);
            compare(actual.amplitude, expected.amplitude, maxState);
            compare(actual.tilt, expected.tilt, maxState);
            compare(actual.engineSpin, expected.engineSpin, maxState);
            compare(actual.cockpitSpin, expected.cockpitSpin, maxState);
            compare(actual.spinRate, expected.spinRate, maxState);
            for (unsigned p = 0; p < 5; ++p)
                for (unsigned i = 0; i < 16; ++i)
                    compare(parts[p].m[i], expectedParts[p].m[i], maxMatrix);
            if (mismatch && failures++ < 12)
                std::cerr << "case=" << count << " matrix=" << maxMatrix << " state=" << maxState << '\n';
            ++count;
        }
        if (count != 4000 || failures)
            throw std::runtime_error(std::to_string(failures) + " engine animation mismatches in " +
                                     std::to_string(count));
        std::cout << "PASS " << count << " original wobble/tilt/spinout cases; matrix error=" << maxMatrix
                  << " state error=" << maxState << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
