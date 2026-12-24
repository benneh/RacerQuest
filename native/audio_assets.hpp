// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
namespace rq {
struct PcmSound {
    unsigned sampleRate = 0, channels = 0;
    std::vector<float> samples;
    size_t frames() const {
        return channels ? samples.size() / channels : 0;
    }
};
struct SoundMapEntry {
    std::string filename;
    bool loop = false;
};
// Owned-game WAV files are PCM16, mono effects or stereo music. RIFF chunks
// are checked before allocating; no decoder or file I/O runs on the audio thread.
PcmSound decodeOriginalWav(const Bytes &bytes);
std::vector<SoundMapEntry> parseOriginalSoundMap(const std::string &text);
std::vector<SoundMapEntry> readOriginalSoundMap(const std::string &dataDirectory);
PcmSound loadOriginalSound(const std::string &dataDirectory, const SoundMapEntry &entry);
} // namespace rq
