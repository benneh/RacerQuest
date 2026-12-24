// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_rules.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("start_tests executable fixture");
        std::ifstream in(argv[2]);
        char mode;
        int count = 0;
        while (in >> mode) {
            bool pass = false;
            if (mode == 'C') {
                RaceStartClock c, w;
                uint32_t sf, pf, wsf, wpf;
                double dt;
                bool started;
                in >> c.flags >> c.time >> sf >> pf >> dt >> w.flags >> w.time >> wsf >> wpf >> started;
                bool actual = advanceOriginalRaceStart(c, sf, pf, dt);
                pass = actual == started && c.flags == w.flags && c.time == w.time && sf == wsf && pf == wpf;
            } else if (mode == 'G') {
                uint32_t flags, w;
                in >> flags >> w;
                applyOriginalRaceGo(flags);
                pass = flags == w;
            } else if (mode == 'B') {
                uint32_t flags, w;
                float speed, throttle, thrust, boost, th, bh;
                in >> flags >> speed >> throttle >> thrust >> boost >> th >> bh >> w;
                pass = updateOriginalStartBoost(flags, speed, throttle, thrust, boost, th, bh) == w;
            }
            if (!pass || !in)
                throw std::runtime_error("Start mismatch case=" + std::to_string(count) + " mode=" + mode);
            ++count;
        }
        if (count != 5000)
            throw std::runtime_error("Missing start fixtures");
        RaceStartClock clock;
        uint32_t sf = 0, pf = 0;
        int ticks = 0, starts = 0;
        while (!clock.running() && ticks < 500) {
            starts += advanceOriginalRaceStart(clock, sf, pf, 1. / 120);
            ++ticks;
        }
        if (ticks < 383 || ticks > 386 || starts != 1 || clock.time != 0 || sf != 1 || (pf & 0x800))
            throw std::runtime_error("Countdown did not start exactly once after 3.2 seconds");
        std::cout << "PASS: 5000 original countdown/Go/start-boost comparisons; countdown ticks=" << ticks
                  << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
