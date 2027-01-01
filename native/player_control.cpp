// SPDX-License-Identifier: AGPL-3.0-or-later
#include "player_control.hpp"
#include <algorithm>
#include <cmath>
namespace rq {
float originalDamageSteering(uint32_t flags0, uint32_t flags1, const EngineDamageState &damage, bool damagedSide) {
    if (!(flags0 & 0x10) || (flags0 & 0x200) || (flags1 & 0x2000000))
        return 0;
    float penalty = 0;
    for (int part = 0; part < 6; ++part)
        if (damage.damage[part] > .8f)
            penalty += part < 3 ? -.33f : .33f;
    // Retail collapses both sides to one before this test, so repairs always pull one way.
    if (damagedSide)
        penalty += .2f;
    return penalty * 1.5f * .6f;
}
float originalSteeringDemand(float stick) {
    if (std::abs(stick) < .05f)
        return 0;
    const float scaled = stick * 1.25f;
    return std::copysign(scaled * scaled * .8f, stick);
}
void easeOriginalManualRoll(float &roll, float target, float speed, double dt, float referenceRate) {
    if (speed < 200)
        target = 0;
    const float step = float(dt * 3.2f);
    if (roll > target)
        roll = std::max(target, roll - step);
    else if (roll < target)
        roll = std::min(target, roll + step);
    if (target == 0 && std::abs(roll) < .1f)
        roll *= keepOriginalFrame(.5f, dt, referenceRate);
}
float stickTurnShare(float stick, float damageSteering, float pitch) {
    const float trim = std::abs(pitch) > .1f ? 1.f - pitch * .4f : 1.f;
    return std::clamp(originalSteeringDemand(std::clamp(stick, -1.f, 1.f) + damageSteering) * trim, -1.f, 1.f);
}
ThrottleAxis originalThrottleAxis(float travel) {
    const float position = std::clamp(travel, 0.f, 1.f) * 2 - 1;
    return {std::clamp((position + 1) * .5f * 1.176468f, 0.f, 1.f), position};
}
float steeringTurnShare(float share, float damageSteering, float pitch) {
    share = std::clamp(share, -1.f, 1.f);
    float limit = std::abs(share);
    // Four fifths of the stick is four fifths of the rate; a full push demands 1.25.
    float demand = limit <= .8f ? limit : .8f + (limit - .8f) * 2.25f;
    float side = share < 0 ? -1.f : 1.f;
    if (damageSteering != 0) {
        const float pulled = originalSteeringDemand(side * std::sqrt(demand / 1.25f) + damageSteering);
        side = pulled < 0 ? -1.f : 1.f;
        demand = std::abs(pulled);
        limit = std::min(demand, 1.f);
    }
    const float trim = std::abs(pitch) > .1f ? 1.f - pitch * .4f : 1.f;
    return side * std::min(trim > 1 ? 1.f : limit, demand * trim);
}
} // namespace rq
