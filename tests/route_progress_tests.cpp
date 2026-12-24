// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_rules.hpp"
#include "race_session.hpp"
#include "racer_data.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
void readCursor(std::istream &in, RouteCursor &c) {
    in >> c.velocity >> c.t >> c.tangentLength;
    for (auto &n : c.nodes)
        in >> n;
    in >> c.end >> c.start >> c.branchSelector >> c.branchFlags;
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("route_progress_tests <exe-unused> <fixture>");
        std::ifstream in(argv[2]);
        int count;
        in >> count;
        if (count != 25)
            throw std::runtime_error("Invalid course count");
        int failures = 0, total = 0, advances = 0;
        float maxError = 0, maxLength = 0;
        for (int track = 0; track < count; ++track) {
            std::string hex;
            float length;
            int finish, segments;
            in >> hex >> length >> finish >> segments;
            Bytes data;
            for (size_t i = 0; i < hex.size(); i += 2)
                data.data.push_back(uint8_t(std::stoul(hex.substr(i, 2), nullptr, 16)));
            auto route = parseRoute(data);
            auto table = buildRouteProgress(route);
            // Follow the actual course spline through three circuits. This composes
            // route advancement, the lap gate and split timing, without claiming a
            // physics replay or exercising alternate-branch mesh rebinding.
            auto targetCursor = initRoute(route), drivenCursor = targetCursor;
            Vec3 previousPosition = evaluateRoutePose(route, targetCursor, 0).position;
            LapGate lapGate;
            TimedRace timedRace;
            auto &score = timedRace.score;
            uint32_t flags0 = 0x22, flags1 = 0;
            while (timedRace.countdown())
                timedRace.beforeStep(flags0, flags1, 0, false, 0, 1. / 120);
            int frames = 0;
            while (!(score.flags & 2) && frames < int(route.points.size()) * 200) {
                timedRace.beforeStep(flags0, flags1, 1, false, 0, 1. / 120);
                targetCursor.t += .02f;
                Vec3 position = evaluateRoutePose(route, targetCursor, 0).position;
                auto advance = advanceRaceRoute(route, drivenCursor, position, previousPosition, 1. / 120);
                if (!advance.complete)
                    throw std::runtime_error("Full course route march exhausted its budget");
                bool crossed = updateOriginalLapGate(lapGate, routeLapProgress(route, drivenCursor, table),
                                                     advance.forward, flags0, table.finishNode, 1. / 120);
                updateOriginalRouteCounters(lapGate, advance.forward, advance.backward);
                timedRace.afterStep(flags0, flags1, crossed, advance.crossingTime, 1. / 120);
                previousPosition = position;
                ++frames;
            }
            if (score.completedLaps != 3 || !(score.flags & 2) || !std::isfinite(score.totalTime) ||
                score.totalTime <= 0 || timedRace.bestLap <= 0) {
                std::cerr << "Track=" << track << " frames=" << frames << " laps=" << score.completedLaps
                          << " progress=" << lapGate.current << " max=" << lapGate.maximum << '\n';
                throw std::runtime_error("Three complete route circuits did not finish a timed run");
            }
            float relative = std::abs(table.length - length) / std::max(1.f, length);
            maxLength = std::max(maxLength, relative);
            if (relative > .00001f || finish != table.finishNode || segments != int(table.entries.size())) {
                ++failures;
                std::cerr << "Track " << track << " length=" << table.length << '/' << length
                          << " finish=" << table.finishNode << '/' << finish << '\n';
            }
            for (int i = 0; i < segments; ++i) {
                RouteProgressEntry expected;
                in >> expected.start >> expected.span >> expected.order;
                const auto &p = table.entries.at(i);
                float error = std::max(std::abs(p.start - expected.start), std::abs(p.span - expected.span));
                maxError = std::max(maxError, error);
                if (error > .00001f || p.order != expected.order) {
                    if (failures++ < 15)
                        std::cerr << "Track " << track << " band=" << i << " progress=" << p.start << '/'
                                  << expected.start << " span=" << p.span << '/' << expected.span
                                  << " order=" << p.order << '/' << expected.order << '\n';
                }
                ++total;
            }
            int cases;
            in >> cases;
            for (int i = 0; i < cases; ++i) {
                double dt;
                Vec3 position, previous;
                RouteCursor c, expected;
                float time;
                int forward, backward;
                in >> dt >> position.x >> position.y >> position.z >> previous.x >> previous.y >> previous.z;
                readCursor(in, c);
                readCursor(in, expected);
                in >> time >> forward >> backward;
                auto result = advanceRaceRoute(route, c, position, previous, dt);
                bool pass = result.complete && result.forward == bool(forward) &&
                            result.backward == bool(backward) && c.nodes == expected.nodes &&
                            c.start == expected.start && c.end == expected.end &&
                            c.branchFlags == expected.branchFlags && std::abs(c.t - expected.t) < .000001f &&
                            std::abs(result.crossingTime - time) < .000001f &&
                            std::abs(c.tangentLength - expected.tangentLength) <
                                .0001f + std::abs(expected.tangentLength) * .000002f;
                if (!pass && failures++ < 15)
                    std::cerr << "Advance track=" << track << " case=" << i << " t=" << c.t << '/'
                              << expected.t << " cross=" << result.crossingTime << '/' << time
                              << " f/b=" << result.forward << result.backward << '/' << forward << backward
                              << '\n';
                ++advances;
            }
            if (!in)
                throw std::runtime_error("Truncated progress fixture");
        }
        if (failures)
            throw std::runtime_error(std::to_string(failures) + " progress mismatches");
        if (advances != 2500)
            throw std::runtime_error("Missing race advance cases");
        std::cout << "PASS: original progress tables on all 25 courses, " << total << " bands and "
                  << advances
                  << " race cursor advances; three timed spline circuits on each course; max progress error="
                  << maxError << " max relative length error=" << maxLength << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
