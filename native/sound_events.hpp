// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
#include <cstdint>
namespace rq {
struct OriginalSoundRequest {
    int sound = 0, priority = 0;
    float pitch = 0, volume = 0;
    bool loop = false, followsSource = false;
    float minDistance = 0, maxDistance = 0;
    float pan = 0;
    bool headphones = false;
    Vec3 headDirection; // +X right, +Y up, +Z forward; native presentation only.
    bool worldPositioned = false;
    Vec3 sourcePosition; // Captured world position, retained through one-shot playback.
    float sourceVolume = -1; // Unattenuated gain; negative keeps the supplied stereo envelope.
    int followingSource = -1;
    uint64_t sourceGeneration = 0;
};
struct SoundEvents {
    std::array<OriginalSoundRequest, 32> sounds{};
    unsigned count = 0;
    void emit(OriginalSoundRequest request) {
        if (count < sounds.size())
            sounds[count++] = request;
        else {
            auto lowest = std::min_element(sounds.begin(), sounds.end(), [](const auto &a, const auto &b) {
                return a.priority < b.priority;
            });
            if (request.priority > lowest->priority)
                *lowest = request;
        }
    }
    void append(const SoundEvents &other) {
        for (unsigned i = 0;
             i < std::min<unsigned>(other.count, other.sounds.size()) && count < sounds.size(); ++i)
            sounds[count++] = other.sounds[i];
    }
};
struct PositionedSound {
    OriginalSoundRequest request;
    Vec3 source;
};
// Simulation events survive multiple fixed steps until presentation consumes
// them once. Positions are captured before any crash recovery teleport.
struct VehicleSoundEvents {
    std::array<PositionedSound, 32> sounds{};
    unsigned count = 0, dropped = 0;
    void emit(OriginalSoundRequest request, Vec3 source) {
        if (count < sounds.size())
            sounds[count++] = {request, source};
        else
            ++dropped;
    }
};
} // namespace rq
