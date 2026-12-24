// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "voice_audio.hpp"
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace rq;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
struct Expected {
    int id;
    unsigned rate, channels;
    uint64_t frames, hash;
    std::string filename;
};
} // namespace
int main(int argc, char **argv) {
    try {
        require(argc == 3, "voice_audio_integration_tests executable voice-fixture");
        auto map = readOriginalSoundMap(argv[2]);
        auto catalog = readVoiceCatalog(argv[1], map);
        std::ifstream fixture(std::string(argv[2]) + "/expected.txt");
        require(bool(fixture), "Missing voice PCM expectations");
        std::vector<Expected> expected;
        std::vector<int> ids;
        Expected entry;
        while (fixture >> entry.id >> entry.rate >> entry.channels >> entry.frames >> entry.hash >>
               entry.filename) {
            expected.push_back(entry);
            ids.push_back(entry.id);
        }
        require(expected.size() > 200, "Incomplete voice fixture");
        auto bank = loadEngineSoundBank(argv[2], nullptr, ids);
        VoicePlayback playback;
        playback.durationMilliseconds.resize(map.size());
        for (const auto &e : expected) {
            require(e.id >= 0 && size_t(e.id) < bank.sounds.size() && bank.sounds[e.id],
                    "Missing preloaded voice PCM");
            const auto &sound = *bank.sounds[e.id];
            require(e.filename == map[e.id].filename && sound.sampleRate == e.rate &&
                        sound.channels == e.channels && sound.frames() == e.frames,
                    "Voice format differs from independent WAV reader");
            uint64_t hash = 14695981039346656037ull;
            for (float sample : sound.samples) {
                require(std::isfinite(sample) && sample >= -1 && sample < 1, "Invalid decoded voice sample");
                uint16_t bits = uint16_t(int16_t(sample * 32768.f));
                hash = (hash ^ (bits & 255)) * 1099511628211ull;
                hash = (hash ^ (bits >> 8)) * 1099511628211ull;
            }
            require(hash == e.hash, "Voice PCM hash differs from independent reader");
            playback.durationMilliseconds[e.id] = uint32_t(sound.frames() * 1000 / sound.sampleRate);
        }
        std::map<int, std::array<int, 3>> requests;
        unsigned preloadRequests = 0;
        for (int pilot = 0; pilot < 23; ++pilot)
            for (int cue : catalog.racePreload) {
                int id = catalog.resolve(1, pilot, cue);
                if (id < 0)
                    continue;
                require(bank.sounds[id] != nullptr, "Original racer preload resolves to missing PCM");
                ++preloadRequests;
            }
        for (int category : {1, 3, 4, 6})
            for (unsigned variant = 0; variant < catalog.sounds[category].size(); ++variant)
                for (unsigned cue = 1; cue < catalog.sounds[category][variant].size(); ++cue) {
                    int id = catalog.resolve(category, int(variant), int(cue));
                    if (id >= 0)
                        requests[id] = {category, int(variant), int(cue)};
                }
        std::array<float, 800> buffer;
        double energy = 0, seconds = 0;
        for (const auto &[id, request] : requests) {
            VoiceState state;
            auto event = playOriginalVoice(state, catalog, playback, request[0], request[1], request[2]);
            require(event && event->request.sound == id, "Voice controller failed to emit loaded cue");
            AudioMixer mixer(bank, 48000);
            AudioFrame frame;
            frame.active = true;
            frame.volume = 1;
            frame.events.emit(event->request);
            mixer.submit(frame);
            frame.events.count = 0;
            const auto &sound = *bank.sounds[id];
            const double duration = double(sound.frames()) / sound.sampleRate;
            const unsigned ticks = unsigned(std::ceil((duration + .1) * 120));
            double voiceEnergy = 0;
            for (unsigned tick = 0; tick < ticks; ++tick) {
                mixer.render(buffer.data(), 400);
                mixer.submit(frame);
                for (float sample : buffer) {
                    require(std::isfinite(sample) && std::abs(sample) <= 1, "Invalid voice mix output");
                    voiceEnergy += double(sample) * sample;
                }
            }
            require(mixer.activeVoices() == 0, "Voice did not end at PCM EOF");
            require(voiceEnergy > 1e-8, "Loaded voice rendered silently");
            energy += voiceEnergy;
            seconds += duration;
        }
        std::cout << "PASS " << expected.size() << " independently checked PCM IDs; " << requests.size()
                  << " pilot/announcer voices rendered to EOF; " << preloadRequests
                  << " original racer preload requests across 23 pilots; seconds=" << seconds
                  << " energy=" << energy << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
