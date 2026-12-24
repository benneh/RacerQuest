// SPDX-License-Identifier: AGPL-3.0-or-later
#include "special_motion.hpp"
#pragma clang fp contract(off)
namespace rq {
namespace {
Vec3 normalized(Vec3 a) {
    float squared = float(double(a.y) * a.y + double(a.z) * a.z + double(a.x) * a.x);
    float n = float(std::sqrt(double(squared)));
    return n >= .0001f ? Vec3{a.x / n, a.y / n, a.z / n} : a;
}
Vec3 crossed(Vec3 a, Vec3 b) {
    return {float(double(a.y) * b.z - double(a.z) * b.y), float(double(a.z) * b.x - double(a.x) * b.z),
            float(double(a.x) * b.y - double(a.y) * b.x)};
}
Vec3 blend(Vec3 a, float x, Vec3 b, float y) {
    return {float(double(a.x) * x + double(b.x) * y), float(double(a.y) * x + double(b.y) * y),
            float(double(a.z) * x + double(b.z) * y)};
}
void rotate(OrientationState &o, int axis, float angle) {
    double radians = double(angle) * 3.14159265358979323846 * .005555555555555556;
    float s = float(std::sin(radians)), c = float(std::cos(radians));
    Vec3 a = o.right, b = o.forward, d = o.up;
    if (axis == 2) {
        o.right = blend(a, c, b, s);
        o.forward = blend(a, -s, b, c);
    } else if (axis == 0) {
        o.forward = blend(b, c, d, s);
        o.up = blend(b, -s, d, c);
    } else {
        o.right = blend(a, c, d, -s);
        o.up = blend(a, s, d, c);
    }
}
} // namespace
void updateOriginalSplineOrientation(OrientationState &o, SplineOrientationState &s, Vec3 &position,
                                     Vec3 proposed, float inputBank, double dt,
                                     const std::function<Vec3(float)> &splinePosition) {
    s.lookAhead = std::clamp(s.lookAhead, .01f, 2.f);
    Vec3 base = splinePosition(0), target = splinePosition(s.lookAhead);
    double dx = double(base.x) - target.x, dy = double(base.y) - target.y, dz = double(base.z) - target.z;
    double distance = dx * float(dx) + dy * dy + dz * float(dz);
    if (distance < 18000)
        s.lookAhead -= -.01f;
    else if (distance > 90000)
        s.lookAhead -= .01f;
    Vec3 direction = normalized(target - position), delta = direction - o.forward;
    Vec3 forward{float(double(delta.x) * .2f + o.forward.x), float(double(delta.y) * .2f + o.forward.y),
                 float(double(delta.z) * .2f + o.forward.z)};
    if (o.flags0 & 0x4000000)
        s.tubeAngle = inputBank * 10;
    else {
        double angle = s.tubeAngle - 2 * dt * s.turnTarget - dt * o.manualTilt * -1000;
        s.tubeAngle = std::clamp(float(angle), -180.f, 180.f) * .98f;
    }
    o.forward = forward;
    o.right = crossed(o.forward, o.up);
    o.up = crossed(o.right, o.forward);
    o.right = normalized(o.right);
    o.forward = normalized(o.forward);
    o.up = normalized(o.up);
    rotate(o, 2, float(dt * o.turnRate * 1.5));
    rotate(o, 0, float(dt * s.pitchRate * 1.5));
    rotate(o, 1, float(dt * s.tubeAngle));
    position = proposed;
    o.tiltAngle = 0;
}
} // namespace rq
