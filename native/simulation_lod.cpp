// SPDX-License-Identifier: AGPL-3.0-or-later
#include "simulation_lod.hpp"
#include <limits>
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
int originalSimulationDistance(Vec3 position, const std::vector<Vec3> &cameras) {
    if (cameras.empty())
        return -1;
    auto squared = [&](Vec3 camera) {
        double x = double(position.x) - camera.x, y = double(position.y) - camera.y,
               z = double(position.z) - camera.z;
        // DistSquared3 spills X and Y before multiplying their extended values.
        return x * float(x) + y * float(y) + z * z;
    };
    float nearest = float(squared(cameras.front()));
    for (size_t i = 1; i < cameras.size(); ++i) {
        double candidate = squared(cameras[i]);
        if (candidate < nearest)
            nearest = float(candidate);
    }
    float distance = float(std::sqrt(double(nearest)));
    if (!std::isfinite(distance) || double(distance) >= std::numeric_limits<int>::max())
        throw std::invalid_argument("Invalid simulation camera distance");
    return int(distance);
}
bool enterOriginalDetailedSimulation(uint32_t flags0, uint32_t &flags1, int distance) {
    if (((double(distance) - 400) * double(.0016666667070239782f) < 1 || (flags0 & 0x20) ||
         (flags1 & 0x4000000)) &&
        (flags1 & 2)) {
        flags1 = (flags1 & ~2u) | 0x10000000;
        return true;
    }
    return false;
}
} // namespace rq
