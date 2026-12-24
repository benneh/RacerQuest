// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <cstdint>
#include <functional>
namespace rq {
using TrackImpactCallback = std::function<void(unsigned)>;
// Dispatch token distinct from every valid model mesh offset.
inline constexpr uint32_t globalTrackTriggerToken = 0xffffffffu;
struct TrackTriggerActor {
    const void *owner = nullptr;
    Vec3 position, forward{0, 1, 0};
    uint32_t flags = 0;
};
inline bool breakableTrackTrigger(unsigned type) {
    return type == 100 || type == 102 || type == 201 || type == 202 || type == 212;
}
struct TrackTrigger {
    uint32_t source = 0, target = 0, next = 0;
    Vec3 center, direction;
    float width = 0, height = 0;
    uint16_t type = 0, flags = 0;
};
// Retail 0x476ac0: bit1 disables, bit2 requires speed >=150, bit32 requires
// a locally controlled pod (flags0 &0x20). Lap indices are zero-based.
inline bool triggerEligible(const TrackTrigger &trigger, float speed, bool local, unsigned lap) {
    const auto flags = trigger.flags;
    return !(flags & 1) && (!(flags & 2) || speed >= 150) && (!(flags & 32) || local) &&
           !(lap < 3 && (flags & (4u << lap)));
}
inline bool triggerInRange(const TrackTrigger &trigger, Vec3 current, Vec3 previous) {
    const float halfWidth = trigger.width * .5f, halfHeight = trigger.height * .5f;
    if (!(current.z < trigger.center.z + halfHeight && trigger.center.z - halfHeight < current.z))
        return false;
    const Vec3 start{trigger.center.x + halfWidth * trigger.direction.y,
                     trigger.center.y - halfWidth * trigger.direction.x, current.z};
    const Vec3 end{trigger.center.x - halfWidth * trigger.direction.y,
                   trigger.center.y + halfWidth * trigger.direction.x, current.z};
    const auto delta = end - start;
    const float squared = dot(delta, delta);
    const float fraction = squared > .001f ? dot(delta, current - start) / squared : 0;
    // Asteroid-break and death-binder volumes use a swept plane crossing.
    // Preserve the original asymmetric equality cases at the plane itself.
    if (trigger.type == 102 || trigger.type == 104) {
        const float plane = dot(trigger.center, trigger.direction);
        return fraction > 0 && fraction < 1 &&
               ((plane < dot(previous, trigger.direction)) == (dot(current, trigger.direction) < plane));
    }
    const auto nearest = start + delta * std::clamp(fraction, 0.f, 1.f);
    const auto distance = nearest - current;
    return distance.x * distance.x + distance.y * distance.y < halfWidth * halfWidth;
}
} // namespace rq
