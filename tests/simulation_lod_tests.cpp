// SPDX-License-Identifier: AGPL-3.0-or-later
#include "simulation_lod.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("simulation_lod_tests exe-unused fixture");
        std::ifstream in(argv[2]);
        auto read = [&](Vec3 &v) { in >> v.x >> v.y >> v.z; };
        Vec3 position;
        int count = 0, failures = 0;
        while (in >> position.x) {
            in >> position.y >> position.z;
            uint32_t flags0, flags1, expectedFlags;
            int cameras, expectedDistance, expectedCalls;
            Vec3 route, expectedPosition;
            in >> flags0 >> flags1;
            read(route);
            in >> cameras;
            if (cameras < 0 || cameras > 4)
                throw std::runtime_error("Invalid camera fixture");
            std::vector<Vec3> views(cameras);
            for (auto &view : views)
                read(view);
            in >> expectedDistance >> expectedFlags >> expectedCalls;
            read(expectedPosition);
            if (!in)
                throw std::runtime_error("Incomplete camera fixture");
            int distance = originalSimulationDistance(position, views);
            bool transition = enterOriginalDetailedSimulation(flags0, flags1, distance);
            if (transition)
                position = route;
            ++count;
            if ((distance != expectedDistance || flags1 != expectedFlags ||
                 int(transition) != expectedCalls || length(position - expectedPosition) != 0) &&
                failures++ < 12)
                std::cerr << "Mismatch case=" << count << " distance=" << distance << '/' << expectedDistance
                          << " flags=" << flags1 << '/' << expectedFlags << " transition=" << transition
                          << '/' << expectedCalls << '\n';
        }
        if (count != 6000 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 6000 original viewport distance/detailed-physics transitions, exact state\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
