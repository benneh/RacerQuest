// SPDX-License-Identifier: AGPL-3.0-or-later
// Adapted from the pinned SW_RACER_RE/src/Swr/swrRace.c; checked against original x86.
#include "physics.hpp"
namespace rq {
// Original VA 0x004774f0. Hitt/Botm dispatch is returned to the caller as an event.
LandingEvent applyOriginalGravity(GravityState &s, const PodStats &p, Vec3 &position, float groundDistance,
                                  double dt) {
    Vec3 down = (s.flags1 & 0x400) ? s.up * -1.f : s.worldDown;
    float distance = groundDistance - p.intersectRadius;
    float hoverDelta = p.hoverHeight - p.intersectRadius;
    float roll = s.rollExtent * std::abs(s.rightAxisZ);
    if (roll > 3)
        distance -= roll - 3;
    if (groundDistance <= 99999)
        s.fallTimer = 0;
    else {
        s.fallTimer = float(s.fallTimer + dt);
        if (s.fallTimer > 3)
            s.flags0 |= 0x1000;
    }
    if (groundDistance <= 30)
        s.flags1 &= ~0x200u;
    else
        s.flags1 |= 0x200;
    if (distance <= 12) {
        s.fallVelocity = float(s.fallVelocity + (1.f - (12.f - distance) / (12.f - hoverDelta)) * dt);
        if (hoverDelta < distance && s.fallVelocity < 0)
            s.fallVelocity *= originalDecelerator(4, float(dt));
    } else
        s.fallVelocity = float(s.fallVelocity + dt * (s.speed < 0 ? 2 : 1));
    s.fallStep = float(dt * s.gravityScale * s.fallVelocity * 30);
    if (s.pitch < 0 && s.speed >= 0 && s.fallStep > 0)
        s.fallStep *= s.pitch * .9f + 1.f;
    LandingEvent event;
    if (s.fallStep <= distance)
        s.flags0 &= ~0x1000000u;
    else {
        float impact = s.fallStep, bounce = s.fallVelocity * 8;
        s.fallStep = distance;
        if (s.fallVelocity > 0)
            s.fallVelocity = -(s.fallVelocity * .2f);
        if (bounce > 4 && !(s.flags0 & 0x1000000))
            event = {true, float((impact / dt) * .5)};
        s.flags0 |= 0x1000000;
    }
    position = position + down * s.fallStep;
    return event;
}
// Original VA 0x0044ae40. Angles and rates are degrees, not radians.
void updateOriginalTurn(float &rate, float &heading, float target, float response, float modifier,
                        float contactKick, double dt) {
    if (rate <= target) {
        if (rate < 0)
            response *= 5;
        rate = float(rate + response * dt);
        if (target < rate)
            rate = target;
    } else {
        if (rate > 0)
            response *= 5;
        rate = float(rate - response * dt);
        if (rate < target)
            rate = target;
    }
    if ((modifier > 0 && rate < 0) || (modifier < 0 && rate > 0))
        rate = 0;
    heading = float(heading + (rate + contactKick + modifier) * dt);
    if (heading > 180)
        heading -= 360;
    if (heading < -180)
        heading += 360;
}
} // namespace rq
