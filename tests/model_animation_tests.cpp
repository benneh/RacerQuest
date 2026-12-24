// SPDX-License-Identifier: AGPL-3.0-or-later
#include "model_animation.hpp"
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
std::istream &operator>>(std::istream &in, ModelAnimationClock &s) {
    return in >> s.flags >> s.start >> s.end >> s.duration >> s.outsideDuration >> s.speed >> s.time >>
           s.key >> s.loopTransition >> s.transitionDuration >> s.transitionFactor >> s.transitionKey >>
           s.transitionTime;
}
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("model_animation_tests fixture");
        std::ifstream in(argv[1]);
        unsigned n, count = 0, failures = 0;
        float timeError = 0, vectorError = 0, factorError = 0;
        while (in >> n) {
            if (n < 2 || n > 100)
                throw std::runtime_error("Invalid fixture key count");
            std::vector<float> times(n);
            std::vector<Vec3> values(n);
            for (auto &v : times)
                in >> v;
            for (auto &v : values)
                in >> v;
            ModelAnimationClock actual, expected;
            double dt;
            float globalSpeed, sample;
            unsigned texture;
            Vec3 vec;
            in >> actual >> dt >> globalSpeed >> expected >> texture >> sample >> vec;
            if (!in)
                throw std::runtime_error("Truncated animation fixture");
            updateOriginalAnimationClock(actual, times, dt, globalSpeed);
            const auto interpolated = originalAnimationVec3(times, values, sample, actual.key);
            const float te = std::abs(actual.time - expected.time),
                        fe = std::abs(actual.transitionFactor - expected.transitionFactor),
                        ve = length(interpolated - vec);
            timeError = std::max(timeError, te);
            factorError = std::max(factorError, fe);
            vectorError = std::max(vectorError, ve);
            if (actual.flags != expected.flags || actual.key != expected.key ||
                actual.transitionKey != expected.transitionKey ||
                actual.transitionTime != expected.transitionTime ||
                actual.transitionDuration != expected.transitionDuration ||
                originalAnimationTextureKey(actual, times) != texture || !std::isfinite(te + fe + ve) ||
                te > .000003f || fe > .000003f || ve > .000003f) {
                if (failures++ < 12)
                    std::cerr << "case=" << count << " flags=" << actual.flags << '/' << expected.flags
                              << " key=" << actual.key << '/' << expected.key << " time_err=" << te
                              << " factor_err=" << fe << " vector_err=" << ve << '\n';
            }
            ++count;
        }
        if (count != 10000 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(count) +
                                     " animation cases");
        // This transition/hitch combination makes the original recurse past
        // the emulator instruction limit. Native playback must fail boundedly.
        ModelAnimationClock recursive{805306450,           0, .3f, .3f, .3f, 2, .3f, 6, .3f, .3f,
                                      1.0151140689849854f, 5, 0};
        std::vector<float> shortKeys;
        for (unsigned i = 0; i < 9; ++i)
            shortKeys.push_back(.3f * i / 8);
        bool bounded = false;
        try {
            updateOriginalAnimationClock(recursive, shortKeys, .2, 1.5f);
        } catch (const std::runtime_error &e) {
            bounded = std::string(e.what()) == "Animation transition recursion limit";
        }
        if (!bounded)
            throw std::runtime_error("Recursive animation guard failed");
        ModelAnimationClock invalid;
        invalid.key = std::numeric_limits<int>::max();
        unsigned rejected = 0;
        try {
            updateOriginalAnimationClock(invalid, shortKeys, .01);
        } catch (const std::runtime_error &) {
            ++rejected;
        }
        try {
            originalAnimationTextureKey(invalid, shortKeys);
        } catch (const std::runtime_error &) {
            ++rejected;
        }
        try {
            originalAnimationVec3(shortKeys, std::vector<Vec3>(9), 0, invalid.key);
        } catch (const std::runtime_error &) {
            ++rejected;
        }
        if (rejected != 3)
            throw std::runtime_error("Out-of-range animation key accepted");
        std::cout << "PASS " << count << " original timeline/flipbook/Vec3 cases; time error=" << timeError
                  << " factor error=" << factorError << " vector error=" << vectorError << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
