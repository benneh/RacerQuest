// SPDX-License-Identifier: AGPL-3.0-or-later
#include "engine_audio.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("engine_audio_tests exe-unused fixture");
        std::ifstream in(argv[2]);
        EngineAudioInput input;
        int count = 0, failures = 0;
        float maxError = 0;
        while (in >> input.flags0) {
            double dt;
            EngineAudioState state, expected;
            OriginalRandom random;
            uint32_t expectedSeed;
            unsigned expectedCount;
            in >> input.flags1 >> input.speed >> input.maximumSpeed >> input.throttle >> input.bumpMass >>
                input.volume >> input.localPlayers >> input.localIndex >> dt >> state.gear[0] >>
                state.gear[1] >> state.brakeBlend[0] >> state.brakeBlend[1] >> state.launchPlayed >>
                random.state >> expected.gear[0] >> expected.gear[1] >> expected.brakeBlend[0] >>
                expected.brakeBlend[1] >> expected.launchPlayed >> expectedSeed >> expectedCount;
            if (!in || expectedCount > 5)
                throw std::runtime_error("Invalid engine audio fixture");
            auto actual = updateOriginalEngineAudio(state, input, dt, random);
            bool mismatch = state.gear != expected.gear || state.launchPlayed != expected.launchPlayed ||
                            random.state != expectedSeed || actual.count != expectedCount;
            float error = std::max(std::abs(state.brakeBlend[0] - expected.brakeBlend[0]),
                                   std::abs(state.brakeBlend[1] - expected.brakeBlend[1]));
            for (unsigned i = 0; i < expectedCount; ++i) {
                OriginalSoundRequest want;
                in >> want.sound >> want.priority >> want.pitch >> want.volume >> want.loop >>
                    want.followsSource >> want.minDistance >> want.maxDistance;
                auto &got = actual.sounds[i];
                mismatch |= want.sound != got.sound || want.priority != got.priority ||
                            want.loop != got.loop || want.followsSource != got.followsSource ||
                            want.minDistance != got.minDistance || want.maxDistance != got.maxDistance;
                error =
                    std::max({error, std::abs(want.pitch - got.pitch), std::abs(want.volume - got.volume)});
            }
            if (!in)
                throw std::runtime_error("Incomplete engine sound events");
            ++count;
            maxError = std::max(maxError, error);
            if ((mismatch || error > 1e-6f) && failures++ < 12)
                std::cerr << "Mismatch case=" << count << " gear=" << state.gear[0] << ',' << state.gear[1]
                          << " expected=" << expected.gear[0] << ',' << expected.gear[1]
                          << " seed=" << random.state << '/' << expectedSeed << " requests=" << actual.count
                          << '/' << expectedCount << " error=" << error << '\n';
        }
        if (count != 6000 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 6000 original engine-audio state/request/RNG cases, max error=" << maxError
                  << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
