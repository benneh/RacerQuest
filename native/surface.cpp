// SPDX-License-Identifier: AGPL-3.0-or-later
#include "surface.hpp"
#pragma clang fp contract(off)
namespace rq {
namespace {
float approach(float value, float target, double amount) {
    return value < target ? std::min(target, float(value + amount)) : std::max(target, float(value - amount));
}
} // namespace
void updateOriginalSurface(MotionState &motion, SurfaceState &state, const SurfaceBehavior *b, Vec3 position,
                           Vec3 previous, float speed, double dt, SurfaceOptions options,
                           const std::function<void(uint32_t)> &trigger) {
    auto &s = motion.speed;
    float bonus = (s.flags0 & 0x2000000) && speed < 75 ? 75 - speed : 0;
    float factor = 1, grip = 1;
    s.flags1 &= 0xff63fb1eu;
    if (b) {
        state.collisionToggles =
            ((state.collisionToggles & ~b->clearCollision) | b->setCollision) & 0xffffff00u;
        if (b->flags & 0x10)
            s.flags1 |= 0x80;
        if (b->flags & 0x20)
            s.flags1 |= 0x400;
        if (b->reaction & 0x2000)
            s.flags1 |= 0x40000;
        if (b->reaction & 0x4000)
            s.flags1 |= 0x80000;
        if ((b->reaction & 0x20000) && (s.flags0 & 0x80) && !(s.flags1 & 0x4000000))
            s.flags1 |= 0x800000;
        if (b->reaction & 0x8000)
            s.flags1 |= 0x100000;
        if (options.debugToggleWallMode)
            s.flags0 ^= 0x2000000;
        if (b->reaction & 1)
            s.flags0 |= 0x2000000;
        if ((b->reaction & 2) && (s.flags0 & 0x2000000)) {
            motion.traction.velocity = position - previous;
            state.transitionValue = 3;
            motion.slopeVelocity = {};
            s.flags0 = (s.flags0 & ~0x2000000u) | 0x4000000;
        }
        if (b->reaction & 4)
            bonus = 200;
        if (b->reaction & 8) {
            factor = .75f;
            if (s.flags0 & 0x2000000)
                s.flags0 &= ~0x800000u;
        }
        if (b->reaction & 0x10) {
            factor = .1f;
            s.flags0 &= ~0x800000u;
        }
        if (b->reaction & 0x20)
            grip = .2f;
        if (s.flags1 & 0x2000000)
            grip = 1;
        if (b->reaction & 0x400)
            s.flags1 |= 1;
        if (b->trigger && trigger)
            trigger(b->trigger);
        if ((b->reaction & 0x1000) && options.reflections)
            s.flags1 |= 0x40;
        if (b->reaction & 0x20000000)
            s.flags1 |= 0x20;
    }
    if (options.specialTrigger && trigger)
        trigger(options.specialTrigger);
    s.surfaceSpeedBonus = approach(s.surfaceSpeedBonus, bonus, dt * 25);
    s.surfaceSpeedFactor = approach(s.surfaceSpeedFactor, factor, dt * .5);
    motion.traction.surfaceGripFactor = approach(motion.traction.surfaceGripFactor, grip, dt * .5);
    state.partSinkOffset = 0;
    if (((double(motion.lodDistance) - 400) * double(.0016666667070239782f) < 1 || (s.flags0 & 0x20) ||
         (s.flags1 & 0x4000000)) &&
        (s.flags1 & 0x80000) && !(s.flags1 & 0x200))
        s.flags0 |= 0x1000;
}
} // namespace rq
