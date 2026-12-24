// SPDX-License-Identifier: AGPL-3.0-or-later
// Original GOG functions 0x46bd20, 0x4788c0, 0x4816b0.
// Audio/fireball emission is returned to the engine instead of invoking render/audio systems.
#include "physics.hpp"
namespace rq {
uint32_t OriginalRandom::next() {
    state = state * 0x41c64e6du + 0x3039u;
    if (state == 0x80000000u)
        return 0;
    return state & 0x80000000u ? 0u - state : state;
}
BoostChargeEvent updateOriginalBoostCharge(uint32_t &flags0, BoostChargeState &s, BoostInputs in, double dt,
                                           OriginalRandom &random) {
    if (!(flags0 & 0x200000) || (flags0 & 0x800000)) {
        flags0 &= ~0x400000u;
        s.stage = 0;
        return {};
    }
    bool charging = (in.digitalThrust != 0 || double(in.throttle) > .6) && in.pitch > .7f;
    if (s.stage == 0) {
        if (charging) {
            s.stage = 1;
            s.timer = 0;
        }
    } else if (s.stage == 1) {
        if (!charging)
            s.stage = 0;
        else {
            // The original compares the x87 sum before rounding the stored timer.
            double next = s.timer + dt;
            s.timer = float(next);
            if (next > 1.f)
                s.stage = 2;
        }
    } else if (s.stage == 2 && in.pitch >= .7f) {
        if (int(in.button) != 0) {
            s.stage = 0;
            return {true, float(double(random.next()) * 4.656612873077393e-10f * .10000000000000003 + .18)};
        }
    } else
        s.stage = 0;
    return {};
}
HeatEvent updateOriginalHeat(SpeedState &speed, HeatState &s, const PodStats &stats, double dt,
                             OriginalRandom &random, const OriginalFireballDispatch &fireball) {
    int side = 0;
    if (speed.flags1 & 0x40000) {
        s.temperature = float(double(s.temperature) - dt * 20.f);
        side = s.manualTilt < -.5f ? -1 : s.manualTilt > .5f ? 1 : 0;
    } else if (speed.flags0 & 0x800000)
        s.temperature = float(double(s.temperature) - dt * stats.heatRate);
    else
        s.temperature = float(double(s.temperature) + dt * stats.coolRate);
    s.temperature = std::min(s.temperature, 100.f);
    if (s.temperature > 0)
        return {};
    s.temperature = 0;
    double sample = double(random.next()) * 4.656612873077393e-10f;
    int part = side < 0 ? int(sample * 3.f) : side > 0 ? 3 - int(sample * -3.f) : int(sample * 6.f);
    HeatEvent event{part, (s.engineStatus[part] & 8) ? 0 : 2 - part / 3};
    if (event.fireballEngine && fireball)
        fireball(event.fireballEngine, .1f, random);
    s.engineStatus[part] |= 8;
    speed.flags0 &= ~0x800000u;
    return event;
}
} // namespace rq
