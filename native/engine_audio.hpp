// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
struct EngineAudioState {
    std::array<int, 2> gear{};
    std::array<float, 2> brakeBlend{1, 1};
    bool launchPlayed = false;
};
struct EngineAudioInput {
    uint32_t flags0 = 0x22, flags1 = 0;
    float speed = 0, maximumSpeed = 300, throttle = 0, bumpMass = 50, volume = .7f;
    int localPlayers = 1, localIndex = 0;
};
using EngineAudioEvents = SoundEvents;
// Original PlayEngineSounds (0x46d7a0), excluding the independent ambient-track
// dispatcher. Pitch remains in original request units, before backend scaling.
EngineAudioEvents updateOriginalEngineAudio(EngineAudioState &state, const EngineAudioInput &input, double dt,
                                            OriginalRandom &random);
} // namespace rq
