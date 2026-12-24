// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_assets.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
template <typename F> void rejects(F fn) {
    try {
        fn();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error("Malformed sound asset was accepted");
}
int main(int argc, char **argv) {
    try {
        if (argc != 2&&argc!=3)
            throw std::runtime_error("audio_assets_tests staged-data-directory [expected-count]");
        auto map = readOriginalSoundMap(argv[1]);
        require(map.size() == 1167 && map[170].filename == "sfx_pod_chop_a_combo_loop.wav" &&
                    map[175].filename == map[176].filename && map[170].loop,
                "Original sound IDs or duplicate entries changed");
        std::ifstream expected(std::string(argv[1]) + "/expected.txt");
        unsigned id, rate, channels;
        uint64_t frames, hash;
        std::string filename;
        int count = 0;
        while (expected >> id >> rate >> channels >> frames >> hash >> filename) {
            require(id < map.size() && filename == map[id].filename, "Invalid sound fixture ID");
            auto sound = loadOriginalSound(argv[1], map[id]);
            require(sound.sampleRate == rate && sound.channels == channels && sound.frames() == frames,
                    "WAV format or frame count differs from independent reader");
            uint64_t actual = 14695981039346656037ull;
            for (float sample : sound.samples) {
                require(std::isfinite(sample) && sample >= -1 && sample < 1, "Invalid PCM sample");
                uint16_t bits = uint16_t(int16_t(sample * 32768.f));
                actual = (actual ^ (bits & 255)) * 1099511628211ull;
                actual = (actual ^ (bits >> 8)) * 1099511628211ull;
            }
            require(actual == hash, "Decoded PCM differs from Python WAV reader");
            ++count;
        }
        // The default fixture includes the career/cutaway and worker49–51 cues.
        require(count == (argc==3?std::stoi(argv[2]):42), "Missing real audio fixtures");
        auto wav = [](bool oddChunk, bool dataFirst) {
            Bytes b;
            auto tag = [&](const char *v) { b.data.insert(b.data.end(), v, v + 4); };
            auto u16 = [&](unsigned v) {
                b.data.push_back(uint8_t(v));
                b.data.push_back(uint8_t(v >> 8));
            };
            auto u32 = [&](unsigned v) {
                u16(v & 65535);
                u16(v >> 16);
            };
            tag("RIFF");
            u32(0);
            tag("WAVE");
            if (oddChunk) {
                tag("JUNK");
                u32(1);
                u16(127);
            }
            auto fmt = [&] {
                tag("fmt ");
                u32(16);
                u16(1);
                u16(2);
                u32(22050);
                u32(88200);
                u16(4);
                u16(16);
            };
            auto pcm = [&] {
                tag("data");
                u32(8);
                u16(0x8000);
                u16(0);
                u16(0x7fff);
                u16(0xffff);
            };
            if (dataFirst) {
                pcm();
                fmt();
            } else {
                fmt();
                pcm();
            }
            unsigned size = unsigned(b.data.size() - 8);
            for (unsigned i = 0; i < 4; ++i)
                b.data[4 + i] = uint8_t(size >> (i * 8));
            return b;
        };
        for (bool odd : {false, true})
            for (bool reordered : {false, true}) {
                auto bytes = wav(odd, reordered);
                auto pcm = decodeOriginalWav(bytes);
                require(pcm.channels == 2 && pcm.frames() == 2 && pcm.samples[0] == -1 &&
                            pcm.samples[1] == 0 && pcm.samples[2] == 32767.f / 32768 &&
                            pcm.samples[3] == -1.f / 32768,
                        "RIFF chunk padding/order or signed stereo PCM decoding failed");
                for (size_t length = 0; length < bytes.data.size(); ++length) {
                    Bytes truncated(std::vector<uint8_t>(bytes.data.begin(), bytes.data.begin() + length));
                    rejects([&] { decodeOriginalWav(truncated); });
                }
            }
        for (size_t offset :
             {size_t(20), size_t(22), size_t(24), size_t(28), size_t(32), size_t(34), size_t(40)}) {
            auto bytes = wav(false, false);
            bytes.data[offset] ^= 0x80;
            rejects([&] { decodeOriginalWav(bytes); });
        }
        for (const char *text : {"NUMSOUNDS=2\na.wav\n", "NUMSOUNDS=1\n../a.wav\n", "NUMSOUNDS=1\n/a.wav\n",
                                 "NUMSOUNDS=99999\na.wav\n", "NUMSOUNDS=1\nNUMSOUNDS=1\na.wav\n", "a.wav\n"})
            rejects([&] { parseOriginalSoundMap(text); });
        rejects([&] { loadOriginalSound(argv[1], {"../a.wav", false}); });
        std::cout << "PASS: 1167 original sound-map IDs, " << count
                  << " WAVs with exact independent PCM hashes, "
                     "22k/11k/music lookup, RIFF ordering/padding and malformed inputs\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
