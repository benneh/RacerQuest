// SPDX-License-Identifier: AGPL-3.0-or-later
#include "model_animation.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
void readMatrix(std::istream &in, Mat4 &m) {
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned r = 0; r < 3; ++r)
            in >> m.m[c * 4 + r];
}
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("computed_node_tests fixture");
        std::ifstream in(argv[1]);
        unsigned orientation, follow, enabled, count = 0, failures = 0;
        float maxError = 0;
        while (in >> orientation >> follow >> enabled) {
            Mat4 parent, expected;
            Vec3 camera, cameraUp, localUp;
            readMatrix(in, parent);
            in >> camera >> cameraUp >> localUp;
            readMatrix(in, expected);
            if (!in)
                throw std::runtime_error("Truncated computed-node fixture");
            const auto actual = originalComputedNodeTransform(parent, camera, cameraUp, localUp, orientation,
                                                              follow, enabled);
            bool mismatch = false;
            for (unsigned i = 0; i < 16; ++i) {
                float error = std::abs(actual.m[i] - expected.m[i]);
                maxError = std::max(maxError, error);
                mismatch |= !std::isfinite(error) || error > .00005f;
            }
            if (mismatch && failures++ < 10)
                std::cerr << "Computed-node mismatch " << count << '\n';
            ++count;
        }
        if (count != 4000 || failures)
            throw std::runtime_error(std::to_string(failures) + " computed-node mismatches");
        std::cout << "PASS " << count << " original computed-node transforms; max matrix error=" << maxError
                  << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
