// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ai.hpp"
#include "racer_data.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("ai_tests executable fixture");
        std::ifstream in(argv[2]);
        int count, failures = 0;
        float maxPace = 0, maxTurn = 0;
        in >> count;
        if (count != 5000)
            throw std::runtime_error("Missing pacing fixtures");
        for (int i = 0; i < count; ++i) {
            AiPacingInput input;
            AiPacingState state, want;
            PodStats stats{}, wantedStats{};
            double dt;
            uint32_t seed, wantSeed;
            in >> input.flags0 >> input.flags1 >> input.rank >> input.gapToPacer >> input.gapToLocal1 >>
                input.gapToLocal2 >> input.trackLength >> input.level >> input.spread >>
                input.rankSpeedFactor >> dt >> seed >> state.pace >> state.decisionTimer >>
                state.offsetTarget >> state.lookAheadDistanceSq >> state.rankBaseline >> state.rankTarget >>
                stats.turnResponse >> stats.maxTurnRate >> want.pace >> want.target >> want.decisionTimer >>
                want.offsetTarget >> want.lookAheadDistanceSq >> want.rankTarget >>
                wantedStats.turnResponse >> wantedStats.maxTurnRate >> wantSeed;
            OriginalRandom random{seed};
            updateOriginalAiPacing(state, stats, input, dt, random);
            auto close = [&](float a, float b) {
                float e = std::abs(a - b) / std::max(1.f, std::abs(b));
                maxPace = std::max(maxPace, e);
                return e <= .000002f;
            };
            bool pass = close(state.pace, want.pace) && close(state.target, want.target) &&
                        close(state.decisionTimer, want.decisionTimer) &&
                        close(state.offsetTarget, want.offsetTarget) &&
                        close(state.lookAheadDistanceSq, want.lookAheadDistanceSq) &&
                        state.rankTarget == want.rankTarget && random.state == wantSeed &&
                        stats.turnResponse == wantedStats.turnResponse &&
                        stats.maxTurnRate == wantedStats.maxTurnRate;
            if (!pass && failures++ < 10)
                std::cerr << "Pacing case=" << i << " pace=" << state.pace << '/' << want.pace
                          << " target=" << state.target << '/' << want.target
                          << " timer=" << state.decisionTimer << '/' << want.decisionTimer
                          << " rank=" << state.rankTarget << '/' << want.rankTarget << '\n';
        }
        int tracks, total = 0;
        in >> tracks;
        if (tracks != 25)
            throw std::runtime_error("Missing autopilot courses");
        for (int track = 0; track < tracks; ++track) {
            std::string hex;
            int cases;
            in >> hex >> cases;
            Bytes data;
            for (size_t i = 0; i < hex.size(); i += 2)
                data.data.push_back(uint8_t(std::stoul(hex.substr(i, 2), nullptr, 16)));
            auto route = parseRoute(data);
            for (int i = 0; i < cases; ++i) {
                AutopilotState s;
                RouteCursor c;
                int script, branch;
                uint32_t seed, wantSeed;
                float throttle, pitch, ahead, turn;
                in >> s.flags0 >> s.flags1 >> s.position.x >> s.position.y >> s.position.z >> s.forward.x >>
                    s.forward.y >> s.forward.z >> s.down.x >> s.down.y >> s.down.z >> s.groundDistance >>
                    s.lookAhead >> s.lookAheadDistanceSq >> s.lodDistance >> s.progress >>
                    s.maximumProgress >> s.pace >> s.maximumTurn >> script >> seed >> c.velocity >> c.t >>
                    c.tangentLength;
                for (auto &n : c.nodes)
                    in >> n;
                in >> c.end >> c.start >> c.branchSelector >> c.branchFlags >> throttle >> pitch >> ahead >>
                    turn >> branch >> wantSeed;
                s.turnTarget = 17.25f;
                OriginalRandom random{seed};
                updateOriginalAutopilot(s, route, c, script, random);
                float error = std::abs(s.turnTarget - turn);
                maxTurn = std::max(maxTurn, error);
                bool pass = std::abs(s.throttle - throttle) < .000002f && s.pitch == pitch &&
                            s.lookAhead == ahead && error < .0003f && c.branchSelector == branch &&
                            random.state == wantSeed;
                if (!pass && failures++ < 20)
                    std::cerr << "Autopilot track=" << track << " case=" << i << " throttle=" << s.throttle
                              << '/' << throttle << " pitch=" << s.pitch << '/' << pitch
                              << " ahead=" << s.lookAhead << '/' << ahead << " turn=" << s.turnTarget << '/'
                              << turn << " branch=" << c.branchSelector << '/' << branch << '\n';
                ++total;
            }
        }
        if (!in || total != 2500)
            throw std::runtime_error("Truncated autopilot fixtures");
        int settingsCount = 0;
        in >> settingsCount;
        if (settingsCount != 320)
            throw std::runtime_error("Missing course AI fixtures");
        for (int i = 0; i < settingsCount; ++i) {
            int planet, track, difficulty, demo;
            TrackAiSettings want;
            in >> planet >> track >> difficulty >> demo >> want.level >> want.spread >> want.script >>
                want.splineVariant;
            auto s = originalTrackAiSettings(planet, track, difficulty, demo);
            if (s.level != want.level || s.spread != want.spread || s.script != want.script ||
                s.splineVariant != want.splineVariant) {
                ++failures;
                std::cerr << "Settings planet=" << planet << " track=" << track
                          << " difficulty=" << difficulty << " level=" << s.level << '/' << want.level
                          << '\n';
            }
        }
        if (!in)
            throw std::runtime_error("Truncated course AI fixtures");
        int proximityCount = 0;
        in >> proximityCount;
        if (proximityCount != 3000)
            throw std::runtime_error("Missing proximity fixtures");
        float maxProximityError = 0;
        for (int i = 0; i < proximityCount; ++i) {
            int count, self;
            Vec3 forward, down;
            float turn;
            PodProximityResult want;
            in >> count >> self >> forward.x >> forward.y >> forward.z >> down.x >> down.y >> down.z >> turn;
            if (count < 1 || count > 20)
                throw std::runtime_error("Invalid proximity count");
            std::vector<ProximityPod> pods(count);
            for (auto &p : pods)
                in >> p.position.x >> p.position.y >> p.position.z >> p.flags0 >> p.disabled;
            in >> want.turnTarget >> want.speedLoss >> want.nearest >> want.count;
            auto s = originalPodProximity(pods, self, forward, down, turn);
            float error = std::abs(s.turnTarget - want.turnTarget);
            maxProximityError = std::max(maxProximityError, error);
            if (error > .00005f || s.speedLoss != want.speedLoss || s.nearest != want.nearest ||
                s.count != want.count) {
                if (failures++ < 20)
                    std::cerr << "Proximity case=" << i << " turn=" << s.turnTarget << '/' << want.turnTarget
                              << " nearest=" << s.nearest << '/' << want.nearest << " count=" << s.count
                              << '/' << want.count << '\n';
            }
        }
        if (!in)
            throw std::runtime_error("Truncated proximity fixtures");
        in >> count;
        if (count != 2000)
            throw std::runtime_error("Missing F0 throttle-flag fixtures");
        for (int i = 0; i < count; ++i) {
            uint32_t flags, expected;
            float cooldown;
            in >> flags >> cooldown >> expected;
            prepareOriginalThrottleFlags(flags, cooldown);
            if (!in || flags != expected)
                throw std::runtime_error("F0 throttle-flag mismatch");
        }
        if (failures)
            throw std::runtime_error(std::to_string(failures) + " AI mismatches");
        std::cout << "PASS: 5000 original AI pacing + 2500 original autopilot + 320 course settings "
                     "comparisons on 25 routes; max "
                     "pace relative error="
                  << maxPace << " max turn error=" << maxTurn
                  << "; 3000 proximity comparisons max error=" << maxProximityError
                  << "; 2000 throttle-flag comparisons\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
