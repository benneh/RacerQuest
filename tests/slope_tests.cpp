// SPDX-License-Identifier: AGPL-3.0-or-later
#include "slope.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("slope_tests executable fixture");
        std::ifstream in(argv[2]);
        bool magnet;
        int count = 0, failed = 0;
        float error = 0, absolute = 0;
        auto near = [&](float a, float b) {
            float e = std::abs(a - b) / std::max(1.f, std::abs(b));
            error = std::max(error, e);
            absolute = std::max(absolute, std::abs(a - b));
            return std::isfinite(a) && e < 5e-6f;
        };
        auto vec = [&](Vec3 a, Vec3 b) {
            bool x = near(a.x, b.x), y = near(a.y, b.y), z = near(a.z, b.z);
            return x && y && z;
        };
        while (in >> magnet) {
            double dt;
            Vec3 normal, down, forward, velocity, want, gradient, outVelocity;
            float tilt, speed, ground, wantTilt;
            in >> dt >> normal >> down >> forward >> velocity >> tilt >> speed >> ground >> want >>
                wantTilt >> gradient >> outVelocity;
            if (!in)
                throw std::runtime_error("Incomplete slope fixture");
            Vec3 actual =
                applyOriginalSlopeSteering(velocity, tilt, normal, forward, down, ground, speed, magnet, dt);
            bool pass = vec(velocity, want) & near(tilt, wantTilt) & vec(actual, gradient) &
                        vec(velocity, outVelocity);
            if (!pass && failed++ < 12)
                std::cerr << "case=" << count << " magnet=" << magnet << " tilt=" << tilt << '/' << wantTilt
                          << " velocity=" << velocity.x << ',' << velocity.y << ',' << velocity.z
                          << " expected=" << want.x << ',' << want.y << ',' << want.z << '\n';
            ++count;
        }
        std::cout << "Slope comparison max normalized=" << error << " absolute=" << absolute << '\n';
        if (count != 6000 || failed)
            throw std::runtime_error(std::to_string(failed) + " slope mismatches / " + std::to_string(count));
        std::cout << "PASS: 6000 original normal/magnet slope cases, speed tiers, ground distance, downhill "
                     "force and automatic turn\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
