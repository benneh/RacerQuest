// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include <stdexcept>
namespace rq {
// Retail TriggerHandler104 chooses an engine before Explode performs its guards.
inline unsigned originalTrackKillSide(OriginalRandom &random) {
    return double(float(random.next())) * 4.6566128730773926e-10 < .5 ? 1u : 2u;
}
// Retail 0x47ca90. Damage dispatch must precede the crash-sound random draw.
inline OriginalSoundRequest applyOriginalTrackImpact(float &thrust, unsigned type, double dt,
                                                     OriginalRandom &random,
                                                     const std::function<void(float)> &damage) {
    float force = 0, deceleration = 0;
    switch (type) {
    case 201:
        force = 100;
        deceleration = 25;
        break;
    case 202:
        force = 600;
        deceleration = 2.5f;
        break;
    case 102:
        force = 300;
        deceleration = 2.5f;
        break;
    case 100:
    case 212:
        break;
    default:
        throw std::runtime_error("Unsupported breakable track impact");
    }
    if (force) {
        thrust *= originalDecelerator(deceleration, float(dt));
        if (damage)
            damage(force);
    }
    const float pitch = float(double(random.next()) * 4.656612873077393e-10f * .15 + .25);
    return {57, 6, pitch, 1, false, false, 10, 500};
}
} // namespace rq
