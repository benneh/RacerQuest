// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_speech.hpp"
#include "voice_audio.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("race_speech_tests executable data-directory oracle");
        auto catalog = readVoiceCatalog(argv[1], readOriginalSoundMap(argv[2]));
        std::ifstream fixture(argv[3]);
        std::string line;
        unsigned cases = 0, dispatches = 0;
        while (std::getline(fixture, line)) {
            std::istringstream row(line);
            auto require = [&](bool ok, const char *message) {
                if (!ok)
                    throw std::runtime_error(std::string(message) + " at case " + std::to_string(cases));
            };
            unsigned count;
            bool multiplayer;
            OriginalRandom random;
            row >> count >> multiplayer >> random.state;
            require(count <= 20, "Invalid roster size");
            std::array<int16_t, 20> previous;
            for (auto &rank : previous)
                row >> rank;
            std::vector<OvertakeSpeechRacer> racers(count);
            for (auto &racer : racers)
                row >> racer.rank >> racer.pilot >> racer.flags0 >> racer.flags1 >> racer.lodDistance;
            VoicePlayback playback;
            playback.enabled = false;
            VoiceState voiceState;
            struct Request {
                size_t slot;
                std::array<int, 5> candidates;
                uint32_t seed;
                int chosen;
            };
            std::vector<Request> requests;
            updateOriginalOvertakeSpeech(
                racers, previous, multiplayer, random,
                [&](size_t slot, const std::array<int, 5> &candidates, OriginalRandom &rng) {
                    Request r{slot, candidates, rng.state, -1};
                    std::optional<VoiceEvent> event;
                    r.chosen = randomOriginalVoice(voiceState, catalog, playback, 1, racers[slot].pilot,
                                                   candidates, rng, event);
                    requests.push_back(r);
                });
            uint32_t seed;
            row >> seed;
            require(random.state == seed, "Final RNG mismatch");
            for (auto rank : previous) {
                int expected;
                row >> expected;
                require(rank == expected, "Rank history mismatch");
            }
            row >> count;
            require(count == requests.size(), "Speech count mismatch");
            for (const auto &r : requests) {
                size_t slot;
                int pilot;
                row >> slot >> pilot;
                require(slot == r.slot && pilot == racers[slot].pilot, "Speech source mismatch");
                for (int candidate : r.candidates) {
                    int expected;
                    row >> expected;
                    require(candidate == expected, "Speech candidates mismatch");
                }
                int chosen;
                row >> seed >> chosen;
                require(r.seed == seed && r.chosen == chosen, "Speech selection/RNG mismatch");
                ++dispatches;
            }
            require(bool(row), "Truncated fixture");
            ++cases;
        }
        if (cases != 8000 || dispatches < 200)
            throw std::runtime_error("Incomplete overtake corpus");
        std::cout << "PASS " << cases << " original overtake speech cases; " << dispatches
                  << " exact source/candidate/selection/RNG dispatches; rank history matches\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
