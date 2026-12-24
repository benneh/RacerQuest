// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("pod_cables_tests executable fixture");
        std::array<PodCableAttachments, 23> anchors;
        for (unsigned pilot = 0; pilot < anchors.size(); ++pilot)
            anchors[pilot] = readPodCableAttachments(argv[1], pilot);
        std::ifstream in(argv[2]);
        unsigned pilot, count = 0, failures = 0;
        float side, level, maximum = 0;
        while (in >> pilot >> side >> level) {
            Mat4 cockpit, engine, expected;
            for (auto &v : cockpit.m)
                in >> v;
            for (auto &v : engine.m)
                in >> v;
            for (auto &v : expected.m)
                in >> v;
            if (!in || pilot >= anchors.size())
                throw std::runtime_error("Invalid cable fixture");
            const auto result = originalPodCableTransform(anchors[pilot], cockpit, engine, side, level);
            bool mismatch = false;
            for (unsigned i = 0; i < 16; ++i) {
                const float error = std::abs(result.m[i] - expected.m[i]);
                maximum = std::max(maximum, error);
                mismatch |= !std::isfinite(result.m[i]) || error > .00003f;
            }
            if (mismatch && failures++ < 10)
                std::cerr << "Mismatch pilot=" << pilot << " case=" << count << '\n';
            ++count;
        }
        if (count != 2944 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(count) +
                                     " cable cases");
        bool rejected = false;
        try {
            readPodCableAttachments(argv[1], 23);
        } catch (const std::exception &) {
            rejected = true;
        }
        if (!rejected)
            throw std::runtime_error("Invalid pilot accepted");
        std::cout << "PASS: " << count << " original/native cable transforms; maximum error=" << maximum
                  << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
