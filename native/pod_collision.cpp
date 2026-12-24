// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_collision.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
namespace {
Vec2 scale(Vec2 v, float f) {
    return {v.x * f, v.y * f};
}
Vec2 add(Vec2 a, Vec2 b) {
    return {a.x + b.x, a.y + b.y};
}
Vec2 scaleAdd(Vec2 a, float f, Vec2 b) {
    return {float(double(b.x) * f + a.x), float(double(b.y) * f + a.y)};
}
Vec2 xy(Vec3 v) {
    return {v.x, v.y};
}
double len(Vec2 v) {
    // rdVector_Len2 spills its squared sum before calling the x87 sqrt helper.
    return std::sqrt(double(float(double(v.y) * v.y + double(v.x) * v.x)));
}
} // namespace
float originalClosestApproach2D(Vec2 a0, Vec2 a1, Vec2 b0, Vec2 b1, Vec2 &a, Vec2 &b, Vec2 &deltaA,
                                Vec2 &deltaB) {
    deltaA = {a1.x - a0.x, a1.y - a0.y};
    deltaB = {b1.x - b0.x, b1.y - b0.y};
    double x = double(deltaA.x) - deltaB.x;
    // Retail retains the unrounded second Y subtraction in the x87 register.
    double y = double(deltaA.y) - (double(b1.y) - b0.y);
    double squared = y * y + x * x;
    if (std::abs(squared) < double(.001f))
        return -1;
    float t = float(-(y * (double(a0.y) - b0.y) + x * (double(a0.x) - b0.x)) / squared);
    t = std::clamp(t, 0.f, 1.f);
    a = scaleAdd(a0, t, deltaA);
    b = scaleAdd(b0, t, deltaB);
    return t;
}
std::vector<PodCollisionEvent> resolveOriginalPodCollision(std::vector<PodCollisionState> &pods,
                                                           unsigned self, double dt) {
    if (self >= pods.size() || !std::isfinite(dt) || dt <= 0)
        throw std::invalid_argument("Invalid pod collision query");
    auto &a = pods[self];
    auto inactive = [](const auto &p) { return (p.flags0 & 0x6000) || (p.flags1 & 0x2000000); };
    if (inactive(a))
        return {};
    int nearest = -1;
    float nearestSquared = 2500;
    for (size_t i = 0; i < pods.size(); ++i) {
        if (i == self || pods[i].disabled)
            continue;
        Vec3 delta = pods[i].position - a.position;
        float squared =
            float(double(delta.z) * delta.z + double(delta.y) * delta.y + double(delta.x) * delta.x);
        if (squared < 2500 && squared <= nearestSquared) {
            nearest = int(i);
            nearestSquared = squared;
        }
    }
    a.bumpSpeed = 0;
    if (nearest < 0 || inactive(pods[nearest]))
        return {};
    auto &b = pods[nearest];
    Vec2 pa, pb, da, db;
    float t = originalClosestApproach2D(xy(a.previous), xy(a.proposed), xy(b.previous), xy(b.proposed), pa,
                                        pb, da, db);
    if (t < 0)
        return {};
    float dx = pa.x - pb.x;
    double dy = double(pa.y) - pb.y;
    if (dy * dy + double(dx) * dx >= 100 || t < .01f)
        return {};
    Vec2 midpoint = scaleAdd(scale(pa, .5f), .5f, pb);
    Vec2 movement = scaleAdd(scale(da, a.mass), b.mass, db);
    float fraction = float((1.0 - t) / (double(b.mass) + a.mass));
    Vec2 center = add(scale(movement, fraction), midpoint);
    float earlier = float(double(t) - double(.05f));
    Vec2 earlierA = scaleAdd(xy(a.previous), earlier, da);
    Vec2 earlierB = scaleAdd(xy(b.previous), earlier, db);
    Vec2 normal{earlierA.x - earlierB.x, earlierA.y - earlierB.y};
    double n = len(normal);
    if (n >= double(.0001f))
        normal = {float(normal.x / n), float(normal.y / n)};
    Vec2 endA = add(center, scale(normal, 5)), endB = add(center, scale(normal, -5));
    Vec2 correctionA{endA.x - a.position.x, endA.y - a.position.y};
    Vec2 correctionB{endB.x - b.position.x, endB.y - b.position.y};
    a.position.x = a.proposed.x = endA.x;
    a.position.y = a.proposed.y = endA.y;
    b.position.x = b.proposed.x = endB.x;
    b.position.y = b.proposed.y = endB.y;
    a.bumpDirection = {-normal.x, -normal.y, 0};
    b.bumpDirection = {normal.x, normal.y, 0};
    a.bumpSpeed = float(len(correctionA) / dt);
    b.bumpSpeed = float(len(correctionB) / dt);
    float maxSpeed = std::max(a.speed, b.speed);
    // Match the original spills: first X and second Y remain extended until subtraction.
    a.collisionVelocity.x = float(double(a.collisionVelocity.x) - double(correctionA.x) * -.5f);
    a.collisionVelocity.y -= correctionA.y * -.5f;
    b.collisionVelocity.x -= correctionB.x * -.5f;
    b.collisionVelocity.y = float(double(b.collisionVelocity.y) - double(correctionB.y) * -.5f);
    return {{self, maxSpeed, a.bumpSpeed}, {unsigned(nearest), maxSpeed, b.bumpSpeed}};
}
} // namespace rq
