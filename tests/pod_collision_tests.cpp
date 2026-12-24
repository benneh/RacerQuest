// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_collision.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("pod_collision_tests executable fixtures");
        std::ifstream in(argv[2]);
        if (!in)
            throw std::runtime_error("Missing pod collision fixtures");
        double maxError = 0, maxAbsolute = 0;
        unsigned caseIndex = 0;
        auto compare = [&](float actual) {
            float expected;
            in >> expected;
            double absolute = std::abs(double(actual) - expected);
            double error = absolute / (1 + std::abs(double(expected)));
            maxError = std::max(maxError, error);
            maxAbsolute = std::max(maxAbsolute, absolute);
            if (!std::isfinite(actual) || error > 2e-6) {
                std::cerr << "case=" << caseIndex << " actual=" << actual << " expected=" << expected << '\n';
                throw std::runtime_error("Original pod contact mismatch");
            }
        };
        auto read2 = [&]() {
            Vec2 v;
            in >> v.x >> v.y;
            return v;
        };
        auto read3 = [&]() {
            Vec3 v;
            in >> v.x >> v.y >> v.z;
            return v;
        };
        auto compare2 = [&](Vec2 v) {
            compare(v.x);
            compare(v.y);
        };
        auto compare3 = [&](Vec3 v) {
            compare(v.x);
            compare(v.y);
            compare(v.z);
        };
        unsigned count;
        in >> count;
        for (caseIndex = 0; caseIndex < count; ++caseIndex) {
            auto a0 = read2(), a1 = read2(), b0 = read2(), b1 = read2();
            auto a = read2(), b = read2(), da = read2(), db = read2();
            compare(originalClosestApproach2D(a0, a1, b0, b1, a, b, da, db));
            compare2(a);
            compare2(b);
            compare2(da);
            compare2(db);
        }
        unsigned fields, contacts = 0;
        in >> fields;
        for (caseIndex = 0; caseIndex < fields; ++caseIndex) {
            unsigned n, self;
            double dt;
            in >> n >> self >> dt;
            std::vector<PodCollisionState> pods(n);
            for (auto &p : pods) {
                p.previous = read3();
                p.proposed = read3();
                p.position = read3();
                p.collisionVelocity = read3();
                p.bumpDirection = read3();
                in >> p.mass >> p.speed >> p.bumpSpeed >> p.flags0 >> p.flags1 >> p.disabled;
            }
            auto events = resolveOriginalPodCollision(pods, self, dt);
            unsigned expectedCount;
            in >> expectedCount;
            if (events.size() != expectedCount) {
                std::cerr << "case=" << caseIndex << " events=" << events.size()
                          << " expected=" << expectedCount << '\n';
                throw std::runtime_error("Original pod collision decision mismatch");
            }
            contacts += !events.empty();
            for (const auto &event : events) {
                unsigned expectedSlot;
                in >> expectedSlot;
                if (event.slot != expectedSlot)
                    throw std::runtime_error("Pod impact dispatch order mismatch");
                compare(event.maximumSpeed);
                compare(event.force);
            }
            for (const auto &p : pods) {
                compare3(p.proposed);
                compare3(p.position);
                compare3(p.collisionVelocity);
                compare3(p.bumpDirection);
                compare(p.bumpSpeed);
            }
        }
        if (!in)
            throw std::runtime_error("Truncated collision fixtures");
        std::cout << "PASS: " << count << " original closest-approach queries and " << fields
                  << " collision fields (" << contacts << " contacts); max normalized error=" << maxError
                  << " max absolute error=" << maxAbsolute << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
