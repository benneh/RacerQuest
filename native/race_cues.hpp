// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
// Audio branch of original countdown lights (0x462da0). Visual animation and
// its random draws are deliberately outside this component.
OriginalSoundRequest updateOriginalCountdownSound(uint32_t &flags, float time);
struct RaceVoiceCue {
    int category = -1, variant = 0, id = -1;
    int delayedCategory = -1, delayedVariant = 0, delayedId = -1;
};
struct GridIntroLines {
    std::array<int16_t, 23> direct{}, reply{};
};
RaceVoiceCue originalGridIntroVoice(const GridIntroLines &lines, unsigned favorite, bool favoriteLocal,
                                   int racerCount, int localPlayers, float &delay, double dt,
                                   uint32_t &speechFlags, OriginalRandom &random);
struct GridIntroduction {
    bool active = false;
    float remaining = 0, voiceDelay = 0;
    void begin() { active = true; remaining = 9.1f; voiceDelay = 2; }
    void skip() { active = false; }
    void advance(double dt) {
        if (active) {
            remaining = float(double(remaining) - dt);
            if (remaining < 0) active = false;
        }
    }
};
// Judge F2 local finish branch, after updating bestLap, before updating ranks.
// Caller dispatches only on the newly awarded final lap.
RaceVoiceCue originalFinishVoice(int16_t rank, int pilot, float lastLap, float bestLap,
                                 uint32_t &speechFlags);
// Original timer HUD (0x460950): four-second split display, blink-gated record
// line and cooldown-aware flag release. Caller excludes finished/paused races.
RaceVoiceCue originalLapRecordVoice(int completedLaps, float currentLapTime, float lastLap,
                                   float bestLap, float recordCooldown, uint32_t &speechFlags);
} // namespace rq
