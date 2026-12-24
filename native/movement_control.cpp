// SPDX-License-Identifier: AGPL-3.0-or-later
#include "movement_control.hpp"
#pragma clang fp contract(off)
namespace rq {
void updateOriginalMovementControl(MotionState &m, GravityState &g, const OrientationState &o, WallState &w,
                                   MovementControlState &c, const PodStats &stats, Vec3 &position,
                                   Vec3 &previous, unsigned damagedSides, double dt,
                                   const std::function<Vec3(Vec3)> &integrate, Vec3 worldDown,
                                   float gravityScale) {
    bool wallMode = (m.speed.flags0 & 0x2000000) != 0;
    if (wallMode) {
        g.worldDown = o.up * -1;
        c.angles = {};
    } else {
        g.worldDown = worldDown;
        g.gravityScale = gravityScale;
        c.angles = computeOriginalTilt(o.forward, o.right, g.worldDown);
    }
    previous = position;
    c.beforeAngles = c.angles;
    if (damagedSides)
        c.turnTarget *= .8f;
    else if (m.speed.flags0 & 0x800000)
        c.turnTarget *= .5f;
    else if (!wallMode)
        c.turnTarget = float((1. - std::abs(double(o.manualTilt)) * .5f) * c.turnTarget);
    float response = stats.turnResponse * m.traction.paceMultiplier;
    if (m.speed.flags1 & 0x400) {
        c.turnTarget *= .5f;
        updateOriginalTurn(c.turnRate, c.angles.x, c.turnTarget, response, w.turnModifier, c.contactKick, dt);
        c.angles.x += c.autoTilt;
    } else
        updateOriginalTurn(c.turnRate, c.angles.x, c.turnTarget, response, w.turnModifier,
                           c.contactKick + c.autoTilt, dt);
    w.turnModifier *= originalDecelerator(1.5f, float(dt));
    if (std::abs(w.turnModifier) < .5f)
        w.turnModifier = 0;
    if (wallMode) {
        double step = double(stats.turnResponse) * m.traction.paceMultiplier * dt;
        c.pitchRate = c.pitchRate <= c.pitchTarget ? std::min(c.pitchTarget, float(c.pitchRate + step))
                                                   : std::max(c.pitchTarget, float(c.pitchRate - step));
    }
    position = integrate(previous);
    if (wallMode) {
        c.terrain = c.splineTerrain;
        m.speed.flags1 |= 0x20000000;
        m.speed.surfaceSpeedFactor = m.traction.surfaceGripFactor = 1;
    }
}
} // namespace rq
