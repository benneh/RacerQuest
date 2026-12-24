// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hover_pads.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("hover_pads_tests executable fixture");
        std::array<PodVisualOffsets, 23> offsets;
        for (unsigned i = 0; i < offsets.size(); ++i)
            offsets[i] = readPodVisualOffsets(argv[1], i);
        std::ifstream in(argv[2]);
        int pod, lod, count = 0, failures = 0;
        float maximum = 0;
        auto vector = [&](Vec3 &v) { in >> v.x >> v.y >> v.z; };
        auto near = [&](float a, float b) {
            float err = std::abs(a - b) / std::max(1.f, std::abs(b));
            maximum = std::max(maximum, err);
            return std::isfinite(a) && err < 2e-6f;
        };
        while (in >> pod >> lod) {
            Vec3 right, forward, up, pos, normal;
            float ground, want;
            vector(right);
            vector(forward);
            vector(up);
            vector(pos);
            vector(normal);
            in >> ground;
            HoverPads pads, expected;
            for (auto &matrix : pads.transforms)
                for (float &v : matrix.m)
                    in >> v;
            in >> want;
            for (auto &matrix : expected.transforms)
                for (float &v : matrix.m)
                    in >> v;
            if (!in || pod < 0 || pod >= 23)
                throw std::runtime_error("Malformed hover fixture");
            float actual =
                updateOriginalHoverPads(pads, offsets[pod], right, forward, up, pos, normal, ground, lod);
            bool pass = near(actual, want);
            for (unsigned i = 0; i < 4; ++i)
                for (int j = 0; j < 16; ++j)
                    if (!near(pads.transforms[i].m[j], expected.transforms[i].m[j])) {
                        if (failures < 12)
                            std::cerr << "pad=" << i << " element=" << j << " actual=" << pads.transforms[i].m[j]
                                      << " expected=" << expected.transforms[i].m[j] << '\n';
                        pass = false;
                    }
            if (!pass && failures++ < 12)
                std::cerr << "Mismatch case=" << count << " lod=" << lod << " distance=" << actual << '/'
                          << want << '\n';
            ++count;
        }
        if (count != 4600 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count) +
                                     " max=" + std::to_string(maximum));
        std::cout << "PASS: 4600 original hover-pad projections, all 23 pods, near-vertical planes, "
                     "hidden-pad preservation and engine clearance; max normalized error="
                  << maximum << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
