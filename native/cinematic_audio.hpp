// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
namespace rq {
struct CinematicPcm {
    unsigned channels=0;
    std::vector<int16_t> samples; // Interleaved signed PCM; source sample rate is in SHDR/FLHD.
    std::size_t frames() const{return channels?samples.size()/channels:0;}
};
CinematicPcm decodeCinematicAudio(const std::vector<uint8_t> &packet);
}
