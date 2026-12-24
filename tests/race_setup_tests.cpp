// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_setup.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("race_setup_tests executable fixture");
        std::ifstream in(argv[2]);
        char kind;
        int grids = 0, heights = 0, orders = 0, inits = 0, rosters = 0, failures = 0;
        std::array<PodStats, 23> localStats, aiStats;
        for (unsigned i = 0; i < 23; ++i) {
            localStats[i] = readPodStats(argv[1], i);
            aiStats[i] = readAiPodStats(argv[1], i);
        }
        float maxError = 0;
        auto vec = [&](Vec3 &v) { in >> v.x >> v.y >> v.z; };
        auto pose = [&](RoutePose &p) {
            vec(p.right);
            vec(p.forward);
            vec(p.up);
            vec(p.position);
        };
        while (in >> kind) {
            if (kind == 'G') {
                int count, slot;
                RoutePose start, want;
                in >> count >> slot;
                pose(start);
                pose(want);
                auto got = originalGridPose(start, count, slot);
                float error = std::max({std::abs(got.position.x - want.position.x),
                                        std::abs(got.position.y - want.position.y),
                                        std::abs(got.position.z - want.position.z)});
                maxError = std::max(maxError, error);
                if (error > .001f || length(got.forward - want.forward) > 0 ||
                    length(got.right - want.right) > 0 || length(got.up - want.up) > 0) {
                    if (failures++ < 10)
                        std::cerr << "Grid count=" << count << " slot=" << slot << " error=" << error << '\n';
                }
                ++grids;
            } else if (kind == 'H') {
                float startZ, hover, distance, want;
                in >> startZ >> hover >> distance >> want;
                if (originalGridHeight(startZ, hover, distance) != want)
                    ++failures;
                ++heights;
            } else if (kind == 'R') {
                int count;
                uint32_t seed, wantSeed;
                in >> count >> seed;
                if (count < 0 || count > 20)
                    throw std::runtime_error("Invalid roster fixture");
                std::vector<RacerOwnership> owners(count);
                std::vector<int> order(count), ordinals(count);
                for (auto &r : owners)
                    in >> r.local >> r.favorite;
                for (auto &i : order)
                    in >> i;
                for (auto &i : ordinals)
                    in >> i;
                in >> wantSeed;
                OriginalRandom random{seed};
                auto got = originalSpawnOrder(owners, random);
                if (got.order != order || got.aiOrdinal != ordinals || random.state != wantSeed) {
                    if (failures++ < 10)
                        std::cerr << "Spawn order case=" << orders << '\n';
                }
                ++orders;
            } else if (kind == 'I') {
                int ordinal;
                AiPacingState want, pacing;
                AutopilotState autoPilot;
                in >> ordinal >> want.pace >> want.target >> want.decisionTimer >> want.rankBaseline >>
                    want.rankTarget;
                initializeOriginalAi(autoPilot, pacing, ordinal);
                if (pacing.pace != want.pace || pacing.target != want.target ||
                    pacing.decisionTimer != want.decisionTimer || pacing.rankBaseline != want.rankBaseline ||
                    pacing.rankTarget != want.rankTarget)
                    ++failures;
                ++inits;
            } else if (kind == 'L') {
                int count, mode;
                unsigned selected, favorite;
                uint32_t seed, wantSeed;
                in >> count >> mode >> selected >> favorite >> seed;
                OriginalRandom random{seed};
                auto got = originalSinglePlayerRoster(selected, favorite, count, mode, random);
                for (int i = 0; i < count; ++i) {
                    unsigned pilot;
                    bool local, fav;
                    std::array<float, 15> want, actual;
                    in >> pilot >> local >> fav;
                    for (auto &f : want)
                        in >> f;
                    const auto &stats =
                        got[i].ownership.local ? localStats[got[i].pilot] : aiStats[got[i].pilot];
                    std::memcpy(actual.data(), &stats, sizeof(stats));
                    if (got[i].pilot != pilot || got[i].ownership.local != local ||
                        got[i].ownership.favorite != fav || actual != want) {
                        if (failures++ < 10)
                            std::cerr << "Roster case=" << rosters << " slot=" << i
                                      << " pilot=" << got[i].pilot << '/' << pilot
                                      << " favorite=" << got[i].ownership.favorite << '/' << fav << '\n';
                    }
                }
                in >> wantSeed;
                if (random.state != wantSeed) {
                    if (failures++ < 10)
                        std::cerr << "Roster RNG case=" << rosters << '\n';
                }
                ++rosters;
            } else
                throw std::runtime_error("Invalid setup fixture");
            if (!in)
                throw std::runtime_error("Truncated setup fixture");
        }
        if (grids != 2100 || heights != 1000 || orders != 2000 || inits != 22 || rosters != 1000 || failures)
            throw std::runtime_error("Race setup failures=" + std::to_string(failures));
        std::cout << "PASS: 2100 original grid poses, 1000 grid heights/rays, 2000 spawn "
                     "orders/RNG/ordinals, 22 AI initializations; "
                     "max grid position error="
                  << maxError << "; 1000 roster/handling sets and RNG match\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
