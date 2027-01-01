// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
namespace rq {
// Original 0x47b000, with explosion animation/dispatch returned to the caller.
int handleOriginalImpact(SpeedState &s, float previousSpeed, float currentSpeed, float speedDrop,
                         float turnModifier, bool invincible, float minimumSpeed, float minimumDrop) {
    if ((s.flags0 & 0x7000) || (s.flags1 & 0x2000000))
        return -1;
    if (s.flags1 & 0x10000000) {
        s.flags1 &= ~0x10000000u;
        return -1;
    }
    if (speedDrop > minimumDrop && previousSpeed > minimumSpeed && !invincible) {
        if (currentSpeed >= 200 && !(s.flags0 & 0x80)) {
            s.throttle = 5;
            s.flags0 |= 0x800000;
            return turnModifier >= 0 ? 2 : 1;
        }
        s.flags0 |= 0x1000;
    }
    return -1;
}
// Original 0x479920. Correction is displacement from contact resolution;
// groundNormal is the supporting plane, not the normal of the wall being hit.
WallHitEvent applyOriginalWallCollision(MotionState &motion, WallState &wall, Vec3 &correction,
                                        Vec3 groundNormal, Vec3 forward, Vec3 worldDown, float speed,
                                        double dt) {
    WallHitEvent event;
    auto &s = motion.speed;
    wall.sinceHit += dt;
    // Share of an original frame this step covers; displacement limits shrink with it.
    const float frames = wall.referenceRate > 0 ? float(dt * wall.referenceRate) : 1.f;
    float projection = dot(groundNormal, correction);
    float len = length(correction);
    float base =
        len >= .1f * frames ? float(std::max(0., double(.7f) - double(projection) / len) * double(1.42857146f)) : 0;
    correction = correction - groundNormal * projection;
    float tangentLength = length(correction);
    if (tangentLength < .01f * frames)
        return event;
    if (wall.referenceRate > 0) {
        if (wall.sinceHit * wall.referenceRate < .99)
            return event;
        wall.sinceHit = 0;
    }
    Vec3 direction = correction * (1 / tangentLength);
    float facing = dot(forward, direction);
    float side = dot(normalize(cross(worldDown, forward)), direction);
    float severity = base * facing * facing;
    bool hard = severity > .7f;
    if (hard) {
        s.flags0 &= ~0x10u;
        if (!(s.flags0 & 0x7000))
            wall.hitCooldown = .1f;
    }
    motion.collisionVelocity = motion.collisionVelocity + direction * (severity * speed * 1.5f);
    if ((s.flags1 & 0x400) || facing >= 0)
        wall.turnModifier = 0;
    else {
        wall.turnModifier = side >= 0 ? std::max(0.f, ((side - facing) - 1) * 2.5f)
                                      : std::min(0.f, ((side + facing) + 1) * 2.5f);
        wall.turnModifier = base * -150.f * wall.turnModifier;
    }
    if (severity > 0 && speed > 100) {
        s.accelThrust *= originalDecelerator(50, wall.referenceRate > 0 ? std::max(float(dt), 1 / wall.referenceRate) : float(dt));
        if (severity > .05f)
            s.flags0 |= 0x40000;
        if (hard)
            event.type = 0x4b506f77; // KPow
        else if (std::abs(facing) > std::abs(side))
            event.type = side >= 0 ? 0x4c744674 : 0x52744674; // LtFt/RtFt
        else
            event.type = side >= 0 ? 0x4c745364 : 0x52745364; // LtSd/RtSd
        event.force = tangentLength / float(dt);
    }
    return event;
}
} // namespace rq
