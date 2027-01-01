// SPDX-License-Identifier: AGPL-3.0-or-later
#include "slope.hpp"
#pragma clang fp contract(off)
namespace rq {
namespace {
double d(Vec3 a, Vec3 b) {
    return double(a.z) * b.z + double(a.y) * b.y + double(a.x) * b.x;
}
Vec3 c(Vec3 a, Vec3 b) {
    return {float(double(a.y) * b.z - double(a.z) * b.y), float(double(a.z) * b.x - double(a.x) * b.z),
            float(double(a.x) * b.y - double(a.y) * b.x)};
}
double len(Vec3 a) {
    // rdVector_Len3 spills the squared sum; its sqrt helper also stores a float.
    return float(std::sqrt(double(float(d(a, a)))));
}
double norm(Vec3 &a) {
    double n = len(a);
    if (n >= double(.0001f))
        a = {float(a.x / n), float(a.y / n), float(a.z / n)};
    return n;
}
Vec3 scaleAdd(Vec3 a, float f, Vec3 b) {
    return {float(double(b.x) * f + a.x), float(double(b.y) * f + a.y), float(double(b.z) * f + a.z)};
}
} // namespace
Vec3 applyOriginalSlopeSteering(Vec3 &velocity, float &autoTilt, Vec3 normal, Vec3 forward, Vec3 down,
                                float ground, float speed, bool magnet, double dt, float referenceRate) {
    double nd = d(normal, down);
    if (nd < -.995 || nd > .995) {
        velocity = velocity * keepOriginalFrame(.9f, dt, referenceRate);
        autoTilt = 0;
        return {};
    }
    Vec3 axis = c(normal, down);
    if (magnet)
        norm(axis);
    Vec3 gradient = c(normal, axis);
    if (!magnet)
        norm(gradient);
    float sine = float(d(gradient, down));
    float steer, force;
    if (magnet) {
        double angle = originalArcSinDegrees(sine);
        steer = float(angle * -1.1111112f);
        if (speed >= 350)
            steer = float((double(steer) - 80) * 5);
        else if (speed >= 300)
            steer = float((double(steer) - 60) * 2.5f);
        else if (speed >= 250)
            steer = float((double(steer) - 40) * 1.6666666f);
        else if (speed >= 200)
            steer = float((double(steer) - 25) * 1.3333334f);
        steer = std::max(steer, 0.f);
        if (angle > 87)
            steer += steer;
        force = steer;
    } else {
        steer = ground <= 50 ? float((1. - double(ground) * .02f) * sine) : 0;
        force = float(double(steer) * steer * 400);
    }
    velocity = scaleAdd(velocity, float(dt + dt), gradient * -force);
    double size = len(velocity);
    if (std::abs(force) < std::abs(size))
        velocity = velocity * float(std::abs(force / size));
    Vec3 flat{gradient.x, gradient.y, 0}, facing{forward.x, forward.y, 0};
    if (norm(flat) < double(.01f))
        flat = normal * -1;
    norm(facing);
    double align = d(flat, facing);
    autoTilt = 0;
    if (magnet) {
        if (align >= 0) {
            double a = originalArcSinDegrees(float(align));
            autoTilt = float((d(facing, axis) <= 0 ? -a : a) * sine);
        }
    } else {
        double scale = 0;
        if (align >= 0) {
            if (align > .70700002f)
                align = (1. - align) * 2.5445292f * .70700002f;
            double t = d(flat, gradient) * align;
            scale = double(flat.y) * facing.x - double(flat.x) * facing.y >= 0 ? t * -2.f : t + t;
        }
        if (double(steer) + double(.15f) < 0) {
            double t = (double(steer) + double(.15f)) * 1.1764705f;
            autoTilt = float(double(t) * t * scale * 600);
        }
    }
    return gradient;
}
} // namespace rq
