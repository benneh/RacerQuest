// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace rq {
// Original local-pod progress history (0x47fdd0), independent of mesh binding.
struct LapGate {
    float current = 0, previous = 0, maximum = 0, idleTime = 0;
    int forwardTicks = 0;
    uint16_t backwardCrossings = 0;
};
bool updateOriginalLapGate(LapGate &state, float progress, bool checkCrossing, uint32_t flags0,
                           int finishNode, double dt);
// Called AFTER the gate, matching UpdateRaceProgress (0x47ffb0).
void updateOriginalRouteCounters(LapGate &state, bool forward, bool backward);
struct RaceScore {
    uint32_t flags = 1;
    std::array<float, 5> lapTimes{};
    float totalTime = 0;
    int completedLaps = 0;
};
struct RaceStartClock {
    uint32_t flags = 0xf00;
    float time = 3.2f;
    bool running() const {
        return (flags & 15) == 1;
    }
};
// Standalone normal-race states 0 and 1 of Judge F0, plus the pod Go!! event.
bool advanceOriginalRaceStart(RaceStartClock &clock, uint32_t &scoreFlags, uint32_t &podFlags1, double dt);
void applyOriginalRaceGo(uint32_t &podFlags0);
uint32_t updateOriginalStartBoost(uint32_t flags1, float speed, float throttle, float thrust, float boost,
                                  float thrustHold, float boostHold);
// Per-racer timing/finish portion of Judge F2 (0x45ea30). Presentation, standings,
// weather, networking and race-wide state transitions are separate responsibilities.
// Returns true only on a newly awarded lap. Invalid lap bounds leave state untouched.
bool updateOriginalRaceScore(RaceScore &score, uint32_t &flags0, uint32_t &flags1, float &bestLap,
                             int lapCount, bool crossed, float crossingTime, double rawDt);
} // namespace rq
