// SPDX-License-Identifier: AGPL-3.0-or-later
#include "standings.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("standings_tests executable fixture");
        std::ifstream in(argv[2]);
        int cases = 0, failures = 0, records = 0;
        float maxError = 0;
        in >> cases;
        if (cases != 4000)
            throw std::runtime_error("Missing standings fixtures");
        auto close = [&](float a, float b) {
            float e = std::abs(a - b) / std::max(1.f, std::abs(b));
            maxError = std::max(maxError, e);
            return e <= .000002f;
        };
        for (int c = 0; c < cases; ++c) {
            int count, laps, local1, local2;
            in >> count >> laps >> local1 >> local2;
            if (count < 1 || count > 20)
                throw std::runtime_error("Invalid fixture roster");
            std::vector<StandingRacer> racers(count), want(count);
            for (int i = 0; i < count; ++i) {
                auto &r = racers[i];
                auto &w = want[i];
                float progress, key;
                in >> r.score.flags >> r.flags0 >> r.score.completedLaps >> r.score.totalTime >>
                    r.progress.current >> r.progress.maximum >> r.gapToLeader >> r.gapToPacer >>
                    r.gapToLocal1 >> r.gapToLocal2 >> progress >> key >> w.rank >> w.flags0 >>
                    w.gapToLeader >> w.gapToPacer >> w.gapToLocal1 >> w.gapToLocal2;
                if (!close(originalRacerProgress(r.score, r.progress), progress) ||
                    !close(originalRacerRankValue(r.score, r.progress), key)) {
                    if (failures++ < 15)
                        std::cerr << "Progress/key mismatch field=" << c << " racer=" << i << '\n';
                }
            }
            updateOriginalStandings(racers, laps, local1, local2);
            for (int i = 0; i < count; ++i) {
                auto &r = racers[i];
                auto &w = want[i];
                bool pass = r.rank == w.rank && r.flags0 == w.flags0 && close(r.gapToLeader, w.gapToLeader) &&
                            close(r.gapToPacer, w.gapToPacer) && close(r.gapToLocal1, w.gapToLocal1) &&
                            close(r.gapToLocal2, w.gapToLocal2);
                if (!pass && failures++ < 15)
                    std::cerr << "Standings field=" << c << " racer=" << i << " rank=" << r.rank << '/'
                              << w.rank << " flags=" << r.flags0 << '/' << w.flags0
                              << " local=" << r.gapToLocal1 << '/' << w.gapToLocal1 << '\n';
                ++records;
            }
        }
        if (!in || records != 42000)
            throw std::runtime_error("Truncated standings fixtures");
        if (failures)
            throw std::runtime_error(std::to_string(failures) + " standings mismatches");
        std::cout << "PASS: 4000 original standings fields, " << records
                  << " racer records, progress/rank/gaps/tethers; max relative error=" << maxError << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
