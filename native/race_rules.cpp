// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_rules.hpp"
#include <algorithm>
namespace rq {
bool advanceOriginalRaceStart(RaceStartClock &clock, uint32_t &scoreFlags, uint32_t &podFlags1, double dt) {
    if ((clock.flags & 15) == 0) {
        clock.time = float(clock.time - dt);
        podFlags1 = clock.time > .05f && clock.time < .3f ? podFlags1 | 0x800 : podFlags1 & ~0x800u;
        if (clock.time < 0) {
            clock.time = 0;
            clock.flags = (clock.flags & 0xfffffff1) | 1;
            scoreFlags |= 1;
            return true;
        }
    } else if (clock.running() && !(clock.flags & 0x20)) {
        clock.time = float(clock.time + dt);
    }
    return false;
}
void applyOriginalRaceGo(uint32_t &podFlags0) {
    podFlags0 = (podFlags0 & 0xfffffff2) | 2;
}
uint32_t updateOriginalStartBoost(uint32_t flags1, float speed, float throttle, float thrust, float boost,
                                  float thrustHold, float boostHold) {
    if ((thrust != 0 && thrustHold > 0 && double(thrustHold) < .2) ||
        (double(throttle) > .6 && boost != 0 && boostHold > 0 && double(boostHold) < .2)) {
        if (!(flags1 & 0x1000)) {
            flags1 |= 0x1000;
            if (flags1 & 0x800)
                flags1 |= 0x2000;
        }
    }
    if ((flags1 & 0x2000) && ((thrust == 0 && double(throttle) <= .6) || speed > 290))
        flags1 &= ~0x2000u;
    return flags1;
}
bool updateOriginalLapGate(LapGate &s, float progress, bool checkCrossing, uint32_t flags0, int finishNode,
                           double dt) {
    checkCrossing |= (flags0 & 0x4000) != 0;
    s.previous = s.current;
    s.current = progress;
    s.idleTime = s.forwardTicks < 9 ? float(dt + s.idleTime) : 0;
    if (!checkCrossing || !(s.current <= .8f || s.previous >= .1f))
        return false;
    float maximum = s.maximum;
    if (s.current < .1f) {
        if (maximum > .8f)
            maximum -= 1;
        if (s.previous > .8f)
            s.previous -= 1;
    }
    if (finishNode >= 0) {
        s.idleTime = 0;
        s.maximum = s.current;
        return s.current >= 1;
    }
    if (maximum < s.current && double(s.previous) - double(.01f) <= maximum) {
        s.idleTime = 0;
        s.maximum = s.current;
        return maximum < 0;
    }
    return false;
}
void updateOriginalRouteCounters(LapGate &s, bool forward, bool backward) {
    if (backward) {
        ++s.backwardCrossings;
        s.forwardTicks = 0;
    }
    if (forward) {
        s.backwardCrossings = 0;
        if (!backward && s.forwardTicks < 200)
            ++s.forwardTicks;
    }
}
bool updateOriginalRaceScore(RaceScore &s, uint32_t &flags0, uint32_t &flags1, float &bestLap, int lapCount,
                             bool crossed, float crossingTime, double rawDt) {
    if (!(s.flags & 1) || (s.flags & 2) || lapCount < 1 || lapCount > 5 || s.completedLaps < 0 ||
        s.completedLaps >= lapCount)
        return false;
    if (crossed) {
        s.totalTime += crossingTime;
        s.lapTimes[s.completedLaps] += crossingTime;
        if ((flags0 & 0x20) && s.lapTimes[s.completedLaps] < bestLap)
            bestLap = s.lapTimes[s.completedLaps];
        if (++s.completedLaps == lapCount) {
            if (flags0 & 0x20)
                flags1 |= 0x4000000;
            s.flags |= 2;
            flags0 = (flags0 & ~0xa00020u) | 0x80;
            flags1 |= 0x2000000;
        } else {
            s.lapTimes[s.completedLaps] = 0;
        }
    } else {
        crossingTime = 0;
    }
    if (!(s.flags & 2)) {
        // Retail F2 uses the raw double directly in x87; the decompiler's float
        // cast is misleading, notably when a split is a rounded copy of rawDt.
        double remainder = rawDt - crossingTime;
        s.totalTime = std::min(float(remainder + s.totalTime), 3000.f);
        auto &lap = s.lapTimes[s.completedLaps];
        lap = std::min(float(remainder + lap), 3000.f);
    }
    return crossed;
}
} // namespace rq
