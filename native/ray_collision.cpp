// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ray_collision.hpp"
#pragma clang fp contract(off)
namespace rq {
namespace {
Vec3 originalCross(Vec3 a, Vec3 b) {
    return {float(double(a.y) * b.z - double(a.z) * b.y), float(double(a.z) * b.x - double(a.x) * b.z),
            float(double(a.x) * b.y - double(a.y) * b.x)};
}
float component(Vec3 v, int i) {
    return i == 0 ? v.x : i == 1 ? v.y : v.z;
}
int dominant(Vec3 v) {
    v = {std::abs(v.x), std::abs(v.y), std::abs(v.z)};
    return v.x >= v.y ? (v.x >= v.z ? 0 : 2) : (v.y >= v.z ? 1 : 2);
}
bool inside(Vec3 p, Vec3 a, Vec3 b, Vec3 c) {
    Vec3 e0 = b - a, e1 = c - b, e2 = a - c;
    Vec3 area = originalCross(e0, e1);
    if (area.x == 0 && area.y == 0 && area.z == 0)
        return false;
    Vec3 n0 = originalCross(a - p, e0), n1 = originalCross(b - p, e1), n2 = originalCross(c - p, e2);
    auto magnitude = [](Vec3 n) { return double(std::abs(n.z)) + std::abs(n.y) + std::abs(n.x); };
    if (magnitude(n0) <= .0001f) {
        if (magnitude(n1) < .001f)
            return true;
        int axis = dominant(n1);
        return component(n1, axis) >= 0 ? component(n2, axis) >= 0 : component(n2, axis) <= 0;
    }
    int axis = dominant(n0);
    return component(n0, axis) >= 0 ? component(n1, axis) >= 0 && component(n2, axis) >= 0
                                    : component(n1, axis) <= 0 && component(n2, axis) <= 0;
}
} // namespace
CollisionPlane originalCollisionPlane(Vec3 a, Vec3 b, Vec3 c) {
    Vec3 n = originalCross(b - a, c - b);
    float squared = float(double(n.x) * n.x + double(n.y) * n.y + double(n.z) * n.z);
    // stdMath_Sqrt spills its x87 result to float before Normalize3Acc divides.
    double size = float(std::sqrt(double(squared)));
    if (size >= .0001f)
        n = {float(n.x / size), float(n.y / size), float(n.z / size)};
    return {n, float(double(a.x) * n.x + double(a.y) * n.y + double(a.z) * n.z)};
}
bool originalRayTriangle(Vec3 a, Vec3 b, Vec3 c, CollisionPlane plane, Vec3 origin, Vec3 direction,
                         float rayLimit, unsigned acceptedFaces, float &distance, Vec3 &point, Vec3 &normal) {
    Vec3 n = plane.normal;
    double facing = double(direction.x) * n.x + double(direction.z) * n.z + double(direction.y) * n.y;
    if (!(acceptedFaces & (facing <= 0 ? 1 : 2)))
        return false;
    double denominator = (double(direction.z) * n.z + double(direction.x) * n.x) + double(direction.y) * n.y;
    if (denominator >= -.0001 && denominator <= .0001)
        return false;
    double numerator =
        plane.offset - (double(n.x) * origin.x + double(n.y) * origin.y + double(n.z) * origin.z);
    double t = numerator / denominator;
    if (t < 0 || t > rayLimit || float(t) >= distance)
        return false;
    Vec3 hit = origin + Vec3{float(t * direction.x), float(t * direction.y), float(t * direction.z)};
    if (!inside(hit, a, b, c))
        return false;
    distance = float(t);
    point = hit;
    normal = facing > 0 ? n * -1.f : n;
    return true;
}
} // namespace rq
