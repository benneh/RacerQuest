// SPDX-License-Identifier: AGPL-3.0-or-later
#include "voice_audio.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
namespace {
float maximumError = 0;
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
VoiceState readState(std::istream &in) {
    VoiceState state;
    for (auto &v : state.categoryCooldown)
        in >> v;
    for (auto &v : state.pilotCooldown)
        in >> v;
    for (auto &v : state.pilotLastCategory)
        in >> v;
    for (auto &v : state.recent)
        in >> v;
    in >> state.recentWrite >> state.delayedId >> state.delayedCategory >> state.delayedVariant;
    return state;
}
void compare(const VoiceState &actual, const VoiceState &expected) {
    auto floats = [](const auto &a, const auto &b) {
        for (unsigned i = 0; i < a.size(); ++i) {
            float error = std::abs(a[i] - b[i]);
            maximumError = std::max(maximumError, error);
            if (!std::isfinite(a[i]) || error > 2e-6f) {
                std::cerr << "timer " << i << " got " << a[i] << " expected " << b[i] << '\n';
                throw std::runtime_error("Voice cooldown mismatch");
            }
        }
    };
    floats(actual.categoryCooldown, expected.categoryCooldown);
    floats(actual.pilotCooldown, expected.pilotCooldown);
    require(actual.pilotLastCategory == expected.pilotLastCategory && actual.recent == expected.recent &&
                actual.recentWrite == expected.recentWrite && actual.delayedId == expected.delayedId &&
                actual.delayedCategory == expected.delayedCategory &&
                actual.delayedVariant == expected.delayedVariant,
            "Voice discrete state mismatch");
}
void compareEvent(std::istream &in, const std::optional<VoiceEvent> &event) {
    unsigned count;
    in >> count;
    require(count == unsigned(event.has_value()), "Voice request count mismatch");
    if (!count)
        return;
    int id, priority, spatial, loop, follows;
    float pitch, volume, low, high;
    in >> id >> priority >> pitch >> volume >> spatial >> loop >> follows >> low >> high;
    const auto &r = event->request;
    require(r.sound == id && r.priority == priority && r.pitch == pitch && r.volume == volume &&
                event->spatial == bool(spatial) && r.loop == bool(loop) && r.followsSource == bool(follows) &&
                r.minDistance == low && r.maxDistance == high,
            "Voice request fields mismatch");
    if (spatial)
        require(event->position.x == 12 && event->position.y == 34 && event->position.z == 56,
                "Voice position changed");
}
} // namespace
int main(int argc, char **argv) {
    unsigned row = 0;
    try {
        require(argc == 4, "voice_audio_tests executable audio-data oracle");
        const auto originalMap = readOriginalSoundMap(argv[2]);
        std::array<VoiceCatalog, 4> catalogs;
        for (unsigned mode = 0; mode < catalogs.size(); ++mode) {
            auto map = originalMap;
            for (unsigned i = 0; i < map.size(); ++i) {
                const auto &name = map[i].filename;
                bool suffix = name.size() >= 5 && name.substr(name.size() - 5) == "a.wav";
                if ((mode == 1 && !suffix) || (mode == 2 && suffix) || (mode == 3 && i % 3))
                    map[i].filename = "missing_" + std::to_string(i) + ".wav";
            }
            catalogs[mode] = readVoiceCatalog(argv[1], map);
        }
        VoicePlayback playback;
        for (unsigned i = 0; i < originalMap.size(); ++i)
            playback.durationMilliseconds.push_back((i * 137) % 11000);
        std::ifstream in(argv[3]);
        require(bool(in), "Missing voice fixture");
        char kind;
        std::array<unsigned, 256> counts{};
        while (in >> kind) {
            ++row;
            ++counts[unsigned(kind)];
            if (kind == 'R') {
                int mode, initialized, category, variant, id, expected;
                in >> mode >> initialized >> category >> variant >> id >> expected;
                int actual = initialized ? catalogs.at(mode).resolve(category, variant, id) : -1;
                if (actual != expected) {
                    std::cerr << "resolve " << mode << ' ' << category << ' ' << variant << ' ' << id
                              << " got " << actual << " expected " << expected << '\n';
                    throw std::runtime_error("Voice resolver mismatch");
                }
            } else {
                int category = 0, variant = 0, id = -1, spatial = 0;
                float pause = 0;
                double dt = 0;
                std::array<int, 5> candidates{};
                if (kind == 'P')
                    in >> category >> variant >> id >> spatial;
                else if (kind == 'Q') {
                    in >> category >> variant;
                    for (auto &v : candidates)
                        in >> v;
                    in >> spatial;
                } else {
                    require(kind == 'D', "Unknown voice fixture kind");
                    in >> pause >> dt;
                }
                OriginalRandom random;
                in >> playback.initialized >> playback.hasRacers >> playback.localPlayers >>
                    playback.enabled >> random.state;
                for (auto &live : playback.live)
                    in >> live.sound >> live.status;
                auto state = readState(in);
                std::optional<VoiceEvent> event;
                Vec3 position{12, 34, 56};
                int result = -1;
                if (kind == 'P')
                    event = playOriginalVoice(state, catalogs[0], playback, category, variant, id,
                                              spatial ? &position : nullptr);
                else if (kind == 'Q')
                    result = randomOriginalVoice(state, catalogs[0], playback, category, variant, candidates,
                                                 random, event, spatial ? &position : nullptr);
                else
                    event = updateOriginalDelayedVoice(state, catalogs[0], playback, pause, dt);
                int expectedResult;
                uint32_t expectedSeed;
                in >> expectedResult >> expectedSeed;
                require(result == expectedResult && random.state == expectedSeed,
                        "Voice selection/RNG mismatch");
                compare(state, readState(in));
                compareEvent(in, event);
            }
            require(bool(in), "Truncated voice fixture");
        }
        require(row == 30740 && counts['P'] == 6000 && counts['Q'] == 4000 && counts['D'] == 4000,
                "Incomplete voice coverage");
        std::cout << "PASS " << row << " original voice resolution, cooldown, repeat/live suppression, "
                  << "random selection/RNG and delayed-reply cases; max float error=" << maximumError << '\n';
    } catch (const std::exception &e) {
        std::cerr << "row " << row << ": " << e.what() << '\n';
        return 1;
    }
}
