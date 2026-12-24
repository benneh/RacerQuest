// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "spatial_audio.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool ok, const char *what) {
    if (!ok)
        throw std::runtime_error(what);
}
int main(int argc, char **argv) {
    unsigned row = 0;
    try {
        require(argc == 3, "spatial_audio_tests exe-unused fixture");
        std::ifstream in(argv[2]);
        unsigned dispatches = 0, placements = 0, arbitration = 0;
        float maxGainError = 0;
        int maxPanError = 0;
        EngineSoundBank bank;
        auto mono = std::make_shared<PcmSound>();
        mono->sampleRate = 48000;
        mono->channels = 1;
        mono->samples = {.5f, .5f, .5f, .5f};
        bank.sounds[166] = mono;
        std::array<float, 9600> output{};
        char kind;
        while (in >> kind) {
            ++row;
            if (kind == 'D') {
                uint32_t flags0, flags1, before, after;
                int distance, players, offset;
                unsigned pilot;
                char path;
                in >> flags0 >> flags1 >> distance >> pilot >> players >> offset >> before >> after >> path;
                auto got = originalEngineSoundDispatch(flags0, flags1, distance, pilot, players, offset);
                require(got.fullEngine == (path == 'F') && got.events.count == unsigned(path == 'L') &&
                            (got.resetTimer ? 0 : before) == after,
                        "Original opponent dispatch differs");
                if (path == 'L') {
                    OriginalSoundRequest want;
                    in >> want.sound >> want.priority >> want.pitch >> want.volume >> want.loop >>
                        want.followsSource >> want.minDistance >> want.maxDistance;
                    const auto &a = got.events.sounds[0];
                    require(a.sound == want.sound && a.priority == want.priority && a.pitch == want.pitch &&
                                a.volume == want.volume && a.loop == want.loop &&
                                a.followsSource == want.followsSource && a.minDistance == want.minDistance &&
                                a.maxDistance == want.maxDistance,
                            "Original opponent sound request differs");
                }
                ++dispatches;
            } else if (kind == 'P') {
                AudioListener listener;
                Vec3 source;
                float volume, low, high;
                bool stereo, audible;
                auto vec = [&](Vec3 &v) { in >> v.x >> v.y >> v.z; };
                vec(listener.position);
                vec(listener.forward);
                vec(listener.up);
                vec(source);
                in >> volume >> low >> high >> stereo >> audible;
                auto got = originalStereoPlacement(source, listener, volume, low, high, stereo);
                require(got.audible == audible, "Original stereo audibility differs");
                if (audible) {
                    float gain;
                    int pan;
                    in >> gain >> pan;
                    maxGainError = std::max(maxGainError, std::abs(got.volume - gain));
                    maxPanError = std::max(maxPanError, std::abs(got.pan - pan));
                    require(std::abs(got.volume - gain) < 2e-6 && got.pan == pan,
                            "Original stereo gain or pan differs");
                }
                ++placements;
            } else if (kind == 'Q') {
                float a, b, master;
                int quantized, pan;
                in >> a >> b >> master >> quantized >> pan;
                AudioMixer mixer(bank, 48000);
                AudioFrame frame;
                frame.active = true;
                frame.volume = master;
                frame.events.count = 2;
                frame.events.sounds[0] = {166, 4, .25f, a, true, false, 0, 0, -1};
                frame.events.sounds[1] = {166, 4, .25f, b, true, false, 0, 0, 1};
                mixer.submit(frame);
                mixer.render(output.data(), 4800);
                int winner = output[9598] > output[9599] ? 0 : 128;
                float amplitude = std::max(output[9598], output[9599]);
                require(mixer.activeVoices() == 1 && winner == pan &&
                            std::abs(amplitude - float(quantized) * (.175f / 32767)) < .00003f,
                        "Original same-frame loop arbitration differs");
                ++arbitration;
            } else
                throw std::runtime_error("Unknown spatial audio fixture row");
            require(bool(in), "Incomplete spatial fixture");
        }
        require(dispatches == 6000 && placements == 8000 && arbitration == 2000,
                "Missing spatial audio cases");
        auto center = originalPanGains(0), left = originalPanGains(-1), right = originalPanGains(1);
        require(center[0] == 1 && center[1] == 1 && left[0] == 1 && left[1] == 0 && right[0] == 0 &&
                    right[1] == 1,
                "Pan channel orientation differs");
        std::cout << "PASS 6000 original opponent requests, 8000 stereo placements and 2000 loop arbitration "
                     "cases, max gain error="
                  << maxGainError << " max pan-step error=" << maxPanError << '\n';
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "row " << row << ": " << e.what() << '\n';
        return 1;
    }
}
