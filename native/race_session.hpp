// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "race_rules.hpp"
namespace rq {
// Standalone timed session. Call once per simulation tick, never while paused.
// The rules are original; VR presentation replaces the original camera sequence.
struct TimedRace {
    RaceStartClock clock;
    RaceScore score;
    float bestLap = 3000, boostHeld = 0;
    static constexpr int laps = 3;
    int lapCount = laps;
    TimedRace() {
        score.flags = 0;
    }
    bool finished() const {
        return (score.flags & 2) != 0;
    }
    bool countdown() const {
        return (clock.flags & 15) == 0;
    }
    bool beforeStep(uint32_t &flags0, uint32_t &flags1, float throttle, bool boost, float speed, double dt) {
        // Finish freezes scoring, not the vehicle simulation.
        if (finished())
            return true;
        if (advanceOriginalRaceStart(clock, score.flags, flags1, dt))
            applyOriginalRaceGo(flags0);
        boostHeld = boost ? float(boostHeld + dt) : 0;
        flags1 = updateOriginalStartBoost(flags1, speed, throttle, 0, boost ? 1.f : 0.f, 0, boostHeld);
        return clock.running();
    }
    bool afterStep(uint32_t &flags0, uint32_t &flags1, bool crossed, float crossingTime, double dt) {
        if (!clock.running())
            return false;
        bool awarded =
            updateOriginalRaceScore(score, flags0, flags1, bestLap, lapCount, crossed, crossingTime, dt);
        if (finished()) {
            clock.flags = (clock.flags & ~0xdu) | 2;
            clock.time = 0;
        }
        return awarded;
    }
};
} // namespace rq
