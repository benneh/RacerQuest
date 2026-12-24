// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
struct SurfaceBehavior {
    uint16_t flags = 0;
    uint32_t reaction = 0, clearCollision = 0, setCollision = 0;
    uint32_t trigger = 0; // Caller-owned identifier, never a host pointer.
};
struct SurfaceState {
    uint32_t collisionToggles = 0xffffff00; // Original Init +0x26c.
    float transitionValue = 0;              // Retail +0x228; written as 3, no retail reader.
    float partSinkOffset = 0;               // Retail +0x250; cleared on every surface update.
};
struct SurfaceOptions {
    bool reflections = true, debugToggleWallMode = false;
    uint32_t specialTrigger = 0;
};
// VA 0x476ea0. Trigger callbacks run at the original points in the update;
// trigger-range evaluation and its effects belong to the caller.
void updateOriginalSurface(MotionState &motion, SurfaceState &state, const SurfaceBehavior *behavior,
                           Vec3 currentPosition, Vec3 previousPosition, float speed, double dt,
                           SurfaceOptions options = {}, const std::function<void(uint32_t)> &trigger = {});
} // namespace rq
