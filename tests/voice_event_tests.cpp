// SPDX-License-Identifier: AGPL-3.0-or-later
#include "recovery.hpp"
#include "voice_audio.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("voice_event_tests executable data-directory oracle");
        auto catalog = readVoiceCatalog(argv[1], readOriginalSoundMap(argv[2]));
        std::array<PodStats, 23> stats;
        for (unsigned i = 0; i < stats.size(); ++i)
            stats[i] = readPodStats(argv[1], i);
        std::ifstream fixture(argv[3]);
        std::string line;
        unsigned cases = 0, repairs = 0, hits = 0, explosions = 0, dispatches = 0, silent = 0;
        double maxError = 0;
        while (std::getline(fixture, line)) {
            std::istringstream row(line);
            char kind;
            unsigned pilot;
            row >> kind >> pilot;
            auto require = [&](bool ok, const char *message) {
                if (!ok)
                    throw std::runtime_error(std::string(message) + " at case " + std::to_string(cases));
            };
            auto compare = [&](float value) {
                float expected;
                row >> expected;
                double error = std::abs(double(value) - expected);
                maxError = std::max(maxError, error);
                require(bool(row) && error < 2e-6, "Float mismatch");
            };
            require(bool(row) && pilot < stats.size(), "Invalid fixture pilot");
            struct Request {
                std::array<int, 5> candidates;
                uint32_t seed;
                int chosen;
            };
            std::vector<Request> requests;
            VoiceState voices;
            VoicePlayback playback;
            // The oracle substitutes final throttled playback. Its separate
            // oracle tests cooldown/output; selection still consumes real RNG.
            playback.enabled = false;
            OriginalSpeechDispatch speech = [&](const std::array<int, 5> &candidates, OriginalRandom &rng) {
                Request request{candidates, rng.state, -1};
                std::optional<VoiceEvent> event;
                request.chosen =
                    randomOriginalVoice(voices, catalog, playback, 1, int(pilot), candidates, rng, event);
                require(!event, "Muted speech emitted playback");
                requests.push_back(request);
            };
            SpeedState speed;
            OriginalRandom random;
            bool active = false;
            EngineDamageState damage;
            HeatState heat;
            RepairEvent repair;
            float timer = 0;
            if (kind == 'R') {
                double dt;
                row >> dt >> speed.flags0 >> speed.flags1 >> random.state >> active >> damage.repairTimer >>
                    damage.warningTimer >> damage.totalDamage;
                for (auto &v : damage.damage)
                    row >> v;
                for (auto &v : damage.worstDamage)
                    row >> v;
                for (auto &v : heat.engineStatus)
                    row >> v;
                repair =
                    repairOriginalEngines(speed, heat, damage, stats[pilot], dt, random, speech, &active);
                ++repairs;
            } else if (kind == 'H') {
                WallHitEvent hit;
                float currentSpeed;
                int lod;
                bool score;
                row >> hit.type >> hit.force >> currentSpeed >> speed.flags0 >> speed.flags1 >> lod >>
                    score >> random.state;
                applyOriginalHitDamage(speed, heat, damage, stats[pilot], hit, random, lod, score, false,
                                       nullptr, currentSpeed, true, speech);
                ++hits;
            } else if (kind == 'E') {
                unsigned side;
                row >> speed.flags0 >> speed.flags1 >> side >> timer >> random.state;
                startOriginalExplosion(speed, timer, side, random, speech);
                ++explosions;
            } else
                require(false, "Unknown fixture kind");
            uint32_t expectedSeed;
            bool expectedActive;
            row >> expectedSeed >> expectedActive;
            require(bool(row) && random.state == expectedSeed, "Final RNG mismatch");
            require(active == expectedActive, "Repair speech flag mismatch");
            if (kind == 'R') {
                compare(damage.repairTimer);
                compare(damage.warningTimer);
                compare(damage.totalDamage);
                for (float value : damage.damage)
                    compare(value);
                for (auto value : heat.engineStatus) {
                    unsigned expected;
                    row >> expected;
                    require(value == expected, "Engine status mismatch");
                }
                int side;
                row >> side;
                require(repair.explodeSide == side, "Repair explosion side mismatch");
            } else if (kind == 'E') {
                uint32_t f0, f1;
                row >> f0 >> f1;
                require(speed.flags0 == f0 && speed.flags1 == f1, "Explosion flags mismatch");
                compare(timer);
            }
            unsigned count;
            row >> count;
            require(count == requests.size(), "Speech dispatch count mismatch");
            for (const auto &request : requests) {
                unsigned variant;
                row >> variant;
                require(variant == pilot, "Speech pilot mismatch");
                for (int candidate : request.candidates) {
                    int expected;
                    row >> expected;
                    require(candidate == expected, "Speech candidates mismatch");
                }
                uint32_t seed;
                int chosen;
                row >> seed >> chosen;
                require(seed == request.seed, "RNG at dispatch mismatch");
                require(chosen == request.chosen, "Chosen speech mismatch");
                silent += chosen < 0;
                ++dispatches;
            }
            require(bool(row), "Truncated fixture");
            ++cases;
        }
        if (repairs != 4000 || hits != 4000 || explosions != 2000 || dispatches < 1000)
            throw std::runtime_error("Incomplete speech event corpus");
        std::cout << "PASS 4000 repair, 4000 hit and 2000 explosion speech cases; dispatches=" << dispatches
                  << " missing-cue selections=" << silent << " max float error=" << maxError << '\n';
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
