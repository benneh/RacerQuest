// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_rules.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool v, const char *m) {
    if (!v)
        throw std::runtime_error(m);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "race_rules_tests executable fixture");
        std::ifstream in(argv[2]);
        char mode;
        int total = 0;
        while (in >> mode) {
            bool pass = true;
            if (mode == 'L') {
                LapGate s, want;
                float progress;
                uint32_t flags;
                bool check, crossed;
                int finish;
                double dt;
                in >> s.current >> s.maximum >> s.idleTime >> s.forwardTicks >> progress >> flags >> check >>
                    finish >> dt >> crossed >> want.current >> want.previous >> want.maximum >> want.idleTime;
                bool actual = updateOriginalLapGate(s, progress, check, flags, finish, dt);
                pass = actual == crossed && s.current == want.current && s.previous == want.previous &&
                       s.maximum == want.maximum && s.idleTime == want.idleTime;
                if (!pass)
                    std::cerr << "gate crossed=" << actual << '/' << crossed << " maximum=" << s.maximum
                              << '/' << want.maximum << " previous=" << s.previous << '/' << want.previous
                              << " idle=" << s.idleTime << '/' << want.idleTime << '\n';
            } else if (mode == 'S') {
                RaceScore s, want;
                uint32_t f0, f1, want0, want1;
                int count;
                float best, wantBest, split;
                bool crossed;
                double dt;
                in >> s.flags >> f0 >> f1 >> count >> s.completedLaps >> s.totalTime;
                for (auto &v : s.lapTimes)
                    in >> v;
                in >> best >> crossed >> split >> dt >> want.flags >> want0 >> want1 >> want.completedLaps >>
                    want.totalTime;
                for (auto &v : want.lapTimes)
                    in >> v;
                in >> wantBest;
                bool expectedAward = crossed && (s.flags & 1) && !(s.flags & 2);
                bool awarded = updateOriginalRaceScore(s, f0, f1, best, count, crossed, split, dt);
                pass = awarded == expectedAward && s.flags == want.flags && f0 == want0 && f1 == want1 &&
                       s.completedLaps == want.completedLaps && s.totalTime == want.totalTime &&
                       s.lapTimes == want.lapTimes && best == wantBest;
                if (!pass) {
                    std::cerr << "score total=" << s.totalTime << '/' << want.totalTime
                              << " laps=" << s.completedLaps << '/' << want.completedLaps << " flags=" << f0
                              << '/' << want0 << ' ' << f1 << '/' << want1 << '\n';
                    for (int i = 0; i < 5; ++i)
                        std::cerr << std::hexfloat << "lap " << i << '=' << s.lapTimes[i] << '/'
                                  << want.lapTimes[i] << '\n';
                    std::cerr << "best=" << best << '/' << wantBest << " award=" << awarded << '/'
                              << expectedAward << " scoreflags=" << s.flags << '/' << want.flags << '\n';
                }
            } else {
                throw std::runtime_error("Unknown race rules fixture");
            }
            require(bool(in), "Truncated race rules fixture");
            if (!pass) {
                std::cerr << "Mismatch case=" << total << " mode=" << mode << '\n';
                return 1;
            }
            ++total;
        }
        require(total == 7000, "Missing race rules cases");
        // Complete a lap, reverse across the finish and cross it again. The second
        // forward crossing alone must not earn another lap; a whole circuit must.
        LapGate gate;
        int awarded = 0;
        auto move = [&](float progress, uint32_t flags = 0x22) {
            awarded += updateOriginalLapGate(gate, progress, true, flags, -1, 1. / 120);
        };
        for (float progress : {.02f, .2f, .4f, .6f, .8f, .98f, .01f})
            move(progress);
        require(awarded == 1, "Complete circuit did not award one lap");
        for (float progress : {.99f, .98f, .99f, .01f, .02f})
            move(progress);
        require(awarded == 1, "Reverse/forward finish-line oscillation awarded a lap");
        for (float progress : {.2f, .4f, .6f, .8f, .98f})
            move(progress);
        move(.01f, 0x4022);
        require(awarded == 2, "Recovery across finish lost a valid lap");
        move(.01f, 0x4022);
        move(.01f, 0x4022);
        require(awarded == 2, "Settling during recovery awarded a duplicate lap");
        LapGate shortcut;
        updateOriginalLapGate(shortcut, .95f, true, 0x22, -1, 1. / 120);
        require(!updateOriginalLapGate(shortcut, .01f, true, 0x22, -1, 1. / 120),
                "Start-to-finish jump awarded an unearned lap");
        gate.forwardTicks = 199;
        gate.backwardCrossings = 5;
        updateOriginalRouteCounters(gate, true, false);
        updateOriginalRouteCounters(gate, true, false);
        require(gate.forwardTicks == 200 && gate.backwardCrossings == 0, "Forward counter cap");
        updateOriginalRouteCounters(gate, true, true);
        require(gate.forwardTicks == 0 && gate.backwardCrossings == 0, "Mixed direction ordering");
        gate.backwardCrossings = 65535;
        updateOriginalRouteCounters(gate, false, true);
        require(gate.backwardCrossings == 0, "Retail 16-bit backward count did not wrap");
        // A crossing splits one tick between two lap times. On final completion,
        // discard the remaining tick and freeze the score on later updates.
        RaceScore score;
        score.totalTime = score.lapTimes[0] = 42;
        uint32_t f0 = 0xa00022, f1 = 0;
        float best = 3000;
        updateOriginalRaceScore(score, f0, f1, best, 2, true, .003f, .008);
        require(score.completedLaps == 1 && std::abs(score.totalTime - 42.008f) < .00001 &&
                    std::abs(score.lapTimes[0] - 42.003f) < .00001 &&
                    std::abs(score.lapTimes[1] - .005f) < .000001,
                "Frame was not split between laps");
        updateOriginalRaceScore(score, f0, f1, best, 2, true, .004f, .008);
        auto frozen = score;
        updateOriginalRaceScore(score, f0, f1, best, 2, true, .004f, .008);
        require(score.flags == 3 && score.completedLaps == 2 && score.totalTime == frozen.totalTime &&
                    score.lapTimes == frozen.lapTimes && f0 == 0x82 && f1 == 0x6000000,
                "Finish did not freeze score or apply original flags");
        std::cout << "PASS: 7000 original local lap-gate/race-score comparisons; reverse crossing, "
                     "recovery, split timing and finish freeze sequences\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
