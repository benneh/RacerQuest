// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_voice.hpp"
#include "race_session.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 4, "grid_intro_tests executable voice-fixture oracle");
        auto assets = loadRaceVoiceAssets(argv[1], argv[2]);
        std::ifstream input(argv[3]);
        unsigned maps = 0, cases = 0;
        char kind;
        while (input >> kind) {
            if (kind == 'I') {
                unsigned pilot;
                int direct, reply;
                input >> pilot >> direct >> reply;
                require(assets->catalog.gridIntro.direct.at(pilot) == direct &&
                        assets->catalog.gridIntro.reply.at(pilot) == reply, "Original intro table mismatch");
                for (auto [category, id] : {std::pair{5, reply},
                                           std::pair{direct < 0 ? 7 : 5, std::abs(direct)}}) {
                    if (!id) continue;
                    const int sound = assets->catalog.resolve(category, 0, id);
                    require(sound >= 0 && assets->bank.sounds[sound], "Missing owned grid announcement");
                }
                ++maps;
            } else if (kind == 'C') {
                unsigned pilot;
                int localFavorite, count, players;
                float delay, expectedDelay;
                double dt;
                uint32_t flags, expectedFlags, expectedRandom;
                OriginalRandom random;
                RaceVoiceCue expected;
                input >> pilot >> localFavorite >> count >> players >> delay >> dt >> flags >> random.state
                      >> expectedDelay >> expectedFlags >> expectedRandom >> expected.category
                      >> expected.variant >> expected.id >> expected.delayedCategory
                      >> expected.delayedVariant >> expected.delayedId;
                auto cue = originalGridIntroVoice(assets->catalog.gridIntro, pilot, localFavorite,
                                                  count, players, delay, dt, flags, random);
                const bool matched = delay == expectedDelay && flags == expectedFlags && random.state == expectedRandom &&
                        cue.category == expected.category && cue.variant == expected.variant &&
                        cue.id == expected.id && cue.delayedCategory == expected.delayedCategory &&
                        cue.delayedVariant == expected.delayedVariant && cue.delayedId == expected.delayedId;
                if (!matched) {
                    std::cerr << "case=" << cases << " pilot=" << pilot << " delay=" << delay << '/'
                              << expectedDelay << " flags=" << flags << '/' << expectedFlags
                              << " rng=" << random.state << '/' << expectedRandom << " cue="
                              << cue.category << ',' << cue.id << ',' << cue.delayedId << '/'
                              << expected.category << ',' << expected.id << ',' << expected.delayedId << '\n';
                    throw std::runtime_error("Original grid announcement timing/selection/RNG mismatch");
                }
                ++cases;
            } else throw std::runtime_error("Unknown oracle row");
            require(bool(input), "Truncated oracle");
        }
        require(maps == 23 && cases == 2400, "Incomplete intro oracle");
        for (int rate : {72, 90, 120}) {
            for (int skipTick : {-1, 0, rate, 3 * rate}) {
                GridIntroduction intro;
                intro.begin();
                TimedRace race;
                uint32_t f0 = 0x20, f1 = 0;
                unsigned frozen = 0;
                const auto clock = race.clock.time;
                for (int tick = 0; tick < rate * 14; ++tick) {
                    const bool held = intro.active;
                    if (held) {
                        if (tick == skipTick) intro.skip();
                        else intro.advance(1. / rate);
                        require(race.clock.time == clock, "Countdown moved during grid introduction");
                        ++frozen;
                    } else race.beforeStep(f0, f1, 1, false, 0, 1. / rate);
                }
                require(!intro.active && !race.countdown(), "Grid introduction failed to release countdown");
                const double wanted = skipTick < 0 ? 9.1 : double(skipTick) / rate;
                require(std::abs(double(frozen) / rate - wanted) < 2. / rate,
                        "Incorrect intro/skip duration");
                intro.begin();
                require(intro.active && intro.remaining == 9.1f && intro.voiceDelay == 2,
                        "Restart retained intro state");
            }
        }
        unsigned soundEvents = 0;
        double energy = 0;
        for (unsigned pilot : {0u, 1u, 5u}) { // Direct Fode, direct Beed, generic + favorite name.
            RaceVoiceController voices(assets);
            AudioMixer mixer(assets->bank, 48000);
            GridIntroduction intro;
            intro.begin();
            OriginalRandom random;
            for (uint32_t seed = 1; ; ++seed) {
                OriginalRandom trial;
                trial.state = seed;
                if (double(trial.next()) * 0x1p-31 >= .5) { random.state = seed; break; }
            }
            uint32_t flags = 0;
            unsigned immediate = 0, replies = 0;
            std::array<float, 800> pcm;
            for (int tick = 0; tick < 30 * 120; ++tick) {
                const auto playing = mixer.activeSoundIds();
                AudioFrame frame;
                frame.active = true;
                auto reply = voices.advance(1. / 120, playing);
                if (reply.sound >= 0) { ++replies; frame.events.emit(reply); }
                auto cue = voices.gridIntro(intro, pilot, true, 12, 1. / 120, flags, random, playing);
                if (cue.sound >= 0) {
                    require(tick >= 239 && !cue.followsSource, "Early or spatial grid announcement");
                    ++immediate;
                    frame.events.emit(cue);
                }
                intro.advance(1. / 120);
                mixer.submit(frame);
                mixer.render(pcm.data(), 400);
                for (float sample : pcm) {
                    require(std::isfinite(sample), "Nonfinite intro PCM");
                    energy += sample * sample;
                }
            }
            require(immediate == 1 && replies == (pilot == 5 ? 1u : 0u) &&
                    mixer.activeVoices() == 0, "Grid announcement/reply repeated or did not finish");
            soundEvents += immediate + replies;
        }
        require(energy > 0, "Grid announcement produced silence");
        std::cout << "PASS " << maps << " owned intro mappings; " << cases
                  << " original delay/eligibility/selection/RNG cases; 72/90/120 Hz hold/skip/restart; "
                  << soundEvents << " immediate/reply sounds rendered to EOF, PCM energy=" << energy << '\n';
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
