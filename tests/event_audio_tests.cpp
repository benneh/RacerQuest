// SPDX-License-Identifier: AGPL-3.0-or-later
#include "event_audio.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("event_audio_tests verified-exe oracle");
        std::ifstream input(argv[2]);
        std::string line;
        unsigned cases = 0, impacts = 0, boosts = 0, explosions = 0;
        double maximumError = 0;
        while (std::getline(input, line)) {
            std::istringstream row(line);
            char kind;
            row >> kind;
            SoundEvents sounds;
            OriginalRandom random;
            SpeedState speed;
            if (kind == 'H') {
                unsigned pilot;
                WallHitEvent hit;
                float currentSpeed;
                int lod;
                bool score, immune, spatial;
                row >> pilot >> hit.type >> hit.force >> currentSpeed >> speed.flags0 >> speed.flags1 >>
                    lod >> score >> immune >> spatial >> random.state;
                HeatState heat;
                EngineDamageState damage;
                OriginalSoundRequest request{-1};
                applyOriginalHitDamage(speed, heat, damage, readPodStats(argv[1], pilot), hit, random, lod,
                                       score, immune, &request, currentSpeed, spatial);
                if (request.sound >= 0)
                    sounds.sounds[sounds.count++] = request;
                ++impacts;
            } else if (kind == 'B') {
                double dt;
                BoostChargeState state;
                BoostInputs controls;
                row >> dt >> speed.flags0 >> state.stage >> state.timer >> controls.throttle >>
                    controls.pitch >> controls.button >> random.state;
                sounds =
                    originalBoostSounds(updateOriginalBoostCharge(speed.flags0, state, controls, dt, random));
                ++boosts;
            } else if (kind == 'E') {
                unsigned side;
                float timer;
                row >> speed.flags0 >> speed.flags1 >> side >> timer >> random.state;
                sounds = originalExplosionSounds(startOriginalExplosion(speed, timer, side, random));
                ++explosions;
            } else
                throw std::runtime_error("Unknown fixture record");
            uint32_t seed;
            unsigned count;
            row >> seed >> count;
            if (!row || seed != random.state || count != sounds.count)
                throw std::runtime_error("Event count/RNG mismatch at case " + std::to_string(cases));
            for (unsigned i = 0; i < count; ++i) {
                OriginalSoundRequest expected;
                row >> expected.sound >> expected.priority >> expected.pitch >> expected.volume >>
                    expected.loop >> expected.followsSource >> expected.minDistance >> expected.maxDistance;
                const auto &actual = sounds.sounds[i];
                double error = std::max(std::abs(double(actual.pitch) - expected.pitch),
                                        std::abs(double(actual.volume) - expected.volume));
                maximumError = std::max(maximumError, error);
                if (!row || actual.sound != expected.sound || actual.priority != expected.priority ||
                    actual.loop != expected.loop || actual.followsSource != expected.followsSource ||
                    actual.minDistance != expected.minDistance ||
                    actual.maxDistance != expected.maxDistance || error > .000001)
                    throw std::runtime_error("Sound request mismatch at case " + std::to_string(cases) +
                                             " error=" + std::to_string(error));
            }
            ++cases;
        }
        if (impacts != 4000 || boosts != 2000 || explosions != 2000)
            throw std::runtime_error("Incomplete event corpus");
        std::cout << "PASS 4000 impact, 2000 boost and 2000 explosion audio request/RNG cases, max error="
                  << maximumError << '\n';
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
