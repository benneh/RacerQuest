// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sphere_collision.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
namespace {
bool finite(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
Vec3 segment(Vec3 p, Vec3 a, Vec3 b) {
    Vec3 edge = b - a;
    double denominator =
        (double(b.x) - a.x) * edge.x + (double(b.y) - a.y) * edge.y + double(edge.z) * edge.z;
    if (denominator <= .001)
        return a;
    double numerator = (double(p.x) * edge.x + double(p.y) * edge.y + double(p.z) * edge.z) -
                       (double(a.x) * edge.x + double(a.y) * edge.y + double(a.z) * edge.z);
    float t = float(numerator / denominator);
    if (t <= 0)
        return a;
    if (t >= 1)
        return b;
    return {float(double(a.x) + double(edge.x) * t), a.y + float(double(edge.y) * t),
            a.z + float(double(edge.z) * t)};
}
float squaredDistance(Vec3 a, Vec3 b) {
    double x = double(a.x) - b.x, y = double(a.y) - b.y, z = double(a.z) - b.z;
    return float(x * x + y * y + z * z);
}
float component(Vec3 v, int axis) {
    return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
}
int dominant(Vec3 v) {
    v = {std::abs(v.x), std::abs(v.y), std::abs(v.z)};
    return v.x >= v.y ? (v.x >= v.z ? 0 : 2) : (v.y >= v.z ? 1 : 2);
}
float magnitudeSum(Vec3 v) {
    return std::abs(v.x) + std::abs(v.y) + std::abs(v.z);
}
bool inside(Vec3 p, Vec3 a, Vec3 b, Vec3 c) {
    Vec3 e0 = b - a, e1 = c - b, e2 = a - c;
    if (length(cross(e0, e1)) == 0)
        return false;
    Vec3 n0 = cross(a - p, e0), n1 = cross(b - p, e1), n2 = cross(c - p, e2);
    if (magnitudeSum(n0) <= .0001f) {
        if (magnitudeSum(n1) < .001f)
            return true;
        int axis = dominant(n1);
        return component(n1, axis) >= 0 ? component(n2, axis) >= 0 : component(n2, axis) <= 0;
    }
    int axis = dominant(n0);
    return component(n0, axis) >= 0 ? component(n1, axis) >= 0 && component(n2, axis) >= 0
                                    : component(n1, axis) <= 0 && component(n2, axis) <= 0;
}
Vec3 closestEdges(Vec3 reference, Vec3 center, Vec3 a, Vec3 b, Vec3 c) {
    Vec3 p = segment(reference, a, b), q = segment(reference, b, c), r = segment(reference, c, a);
    float best = squaredDistance(center, p), d = squaredDistance(center, q);
    if (d < best) {
        p = q;
        best = d;
    }
    if (squaredDistance(center, r) < best)
        p = r;
    return p;
}
} // namespace
OriginalSphereQuery::OriginalSphereQuery(Vec3 c, float r, Vec3 u, float hi, float lo)
    : center(c), up(u), radius(r), upper(hi), lower(lo), radiusSquared(r * r), distanceSquared(r * r * 1.1f) {
    if (!finite(c) || !finite(u) || !std::isfinite(r) || !std::isfinite(hi) || !std::isfinite(lo) || r <= 0 ||
        !std::isfinite(distanceSquared) || hi < lo || hi > r || lo < -r || std::abs(length(u) - 1) > .001f)
        throw std::runtime_error("Invalid original sphere query");
}
void OriginalSphereQuery::record(Vec3 p, Vec3 n, float d) {
    // Original 0x441390: within 0.01 squared units, prefer the more direct face.
    // The x87 implementation spills X for the new normal and Z for the old
    // normal, retaining the other differences at extended precision.
    bool accept = d <= double(distanceSquared) - .01f;
    if (!accept) {
        long double dx = static_cast<long double>(center.x) - p.x,
                    dy = static_cast<long double>(center.y) - p.y,
                    dz = static_cast<long double>(center.z) - p.z;
        long double oldFacing =
            (dx * normal.x + dy * normal.y) + static_cast<long double>(float(dz)) * normal.z;
        long double newFacing = (dy * n.y + dz * n.z) + static_cast<long double>(float(dx)) * n.x;
        accept = oldFacing < newFacing;
    }
    if (accept) {
        closest = p;
        normal = n;
        distanceSquared = d;
        recorded = true;
    }
}
void OriginalSphereQuery::edges(Vec3 reference, Vec3 a, Vec3 b, Vec3 c, Vec3 n) {
    Vec3 p = closestEdges(reference, center, a, b, c);
    float distance = squaredDistance(center, p);
    if (distance <= distanceSquared)
        record(p, n, distance);
}
void OriginalSphereQuery::clipped(Vec3 p, Vec3 a, Vec3 b, Vec3 c, Vec3 n, float distance) {
    float hi = dot(center, up) + upper, lo = dot(center, up) + lower;
    float height = dot(p, up);
    if (height > lo && height < hi) {
        record(p, n, distance);
        return;
    }
    auto classify = [&](Vec3 v) {
        float h = dot(v, up);
        return h < lo ? -1 : h > hi ? 2 : 0;
    };
    auto intersect = [&](Vec3 x, Vec3 y, float plane) {
        Vec3 direction = y - x;
        float squared = float(double(direction.x) * direction.x + double(direction.y) * direction.y +
                              double(direction.z) * direction.z);
        double len = std::sqrt(double(squared));
        if (len >= .0001)
            direction = {float(direction.x / len), float(direction.y / len), float(direction.z / len)};
        double denominator =
            double(direction.x) * up.x + double(direction.y) * up.y + double(direction.z) * up.z;
        if (denominator == 0)
            return x;
        double height = double(x.x) * up.x + double(x.y) * up.y + double(x.z) * up.z;
        float distance = float((plane - height) / denominator);
        return x + direction * distance;
    };
    int ca = classify(a), cb = classify(b), cc = classify(c);
    int region = ca + cb + cc + 3;
    float plane = hi;
    switch (region) {
    case 1:
        plane = lo;
        break;
    case 2:
    case 5: {
        if (region == 2)
            plane = lo;
        if (ca != 0) {
            Vec3 x = intersect(a, b, plane), y = intersect(a, c, plane);
            edges(p, x, b, y, n);
            edges(p, y, b, c, n);
        } else if (cb == 0) {
            Vec3 x = intersect(c, a, plane), y = intersect(c, b, plane);
            edges(p, x, a, y, n);
            edges(p, y, a, b, n);
        } else {
            Vec3 x = intersect(b, c, plane), y = intersect(b, a, plane);
            edges(p, x, c, y, n);
            edges(p, y, c, a, n);
        }
        return;
    }
    case 3:
    case 6: {
        Vec3 x, y, z, w;
        if (cb == cc) {
            x = intersect(a, b, hi);
            y = intersect(a, c, hi);
            z = intersect(a, c, lo);
            w = intersect(a, b, lo);
        } else if (cc == ca) {
            x = intersect(b, c, hi);
            y = intersect(b, a, hi);
            z = intersect(b, a, lo);
            w = intersect(b, c, lo);
        } else {
            x = intersect(c, a, hi);
            y = intersect(c, b, hi);
            z = intersect(c, b, lo);
            w = intersect(c, a, lo);
        }
        edges(p, x, y, z, n);
        edges(p, x, z, w, n);
        return;
    }
    case 4: {
        // One vertex inside, one above and one below the slab: three triangles.
        Vec3 middle, high, low;
        if (ca == 0) {
            middle = a;
            high = cb == 2 ? b : c;
            low = cb == 2 ? c : b;
        } else if (cb == 0) {
            middle = b;
            high = cc == 2 ? c : a;
            low = cc == 2 ? a : c;
        } else {
            middle = c;
            high = ca == 2 ? a : b;
            low = ca == 2 ? b : a;
        }
        Vec3 x = intersect(high, low, hi), y = intersect(middle, high, hi);
        Vec3 z = intersect(high, low, lo), w = intersect(middle, low, lo);
        edges(p, x, y, middle, n);
        edges(p, x, middle, z, n);
        edges(p, middle, w, z, n);
        return;
    }
    case 7:
        break;
    default:
        return;
    }
    if (ca == 0)
        edges(p, a, intersect(a, b, plane), intersect(a, c, plane), n);
    else if (cb != 0)
        edges(p, c, intersect(c, a, plane), intersect(c, b, plane), n);
    else
        edges(p, b, intersect(b, c, plane), intersect(b, a, plane), n);
}
void OriginalSphereQuery::triangle(Vec3 a, Vec3 b, Vec3 c, Vec3 n, float plane, bool bothFaces,
                                   unsigned face) {
    bool back = dot(center - a, n) < 0;
    if (back && !bothFaces)
        return;
    // 0x480890 retains the plane subtraction at x87 precision, then stores
    // each float offset before adding the center. Near-zero distances amplify
    // even one ULP of projection error during the subsequent normalization.
    double projection =
        double(plane) - (double(center.x) * n.x + double(center.y) * n.y + double(center.z) * n.z);
    Vec3 offset{float(projection * n.x), float(projection * n.y), float(projection * n.z)};
    Vec3 p = center + offset;
    float distance = squaredDistance(center, p);
    if (distance > radiusSquared)
        return;
    if (!inside(p, a, b, c)) {
        p = closestEdges(p, center, a, b, c);
        distance = squaredDistance(center, p);
    }
    if (distance > distanceSquared)
        return;
    recorded = false;
    if (back) {
        n = n * -1;
        std::swap(b, c);
    }
    clipped(p, a, b, c, n, distance);
    if (recorded)
        selectedFace = face;
}
SphereResolution OriginalSphereQuery::resolve() const {
    SphereResolution result;
    result.position = center;
    if (distanceSquared >= radiusSquared)
        return result;
    result.hit = true;
    result.normal = normal;
    result.point = closest;
    Vec3 away = normalize(center - closest), horizontal = cross(cross(away, up), up);
    float len = length(horizontal);
    if (len >= .01f) {
        horizontal = horizontal * (1 / len);
        Vec3 top = horizontal * std::sqrt(radiusSquared - upper * upper) + up * upper;
        Vec3 bottom = horizontal * std::sqrt(radiusSquared - lower * lower) + up * lower;
        if (dot(cross(top, away), cross(bottom, away)) >= 0) {
            Vec3 extent = dot(normal, up) > 0 ? bottom : top;
            result.direction = normalize(bottom);
            result.position = center + normal * (dot(normal, closest) - dot(normal, center + extent));
        } else {
            result.position = center + away * (radius - std::sqrt(distanceSquared));
            result.direction = normal * -1;
        }
    } else {
        float amount =
            dot(up, away) >= 0 ? -lower - std::sqrt(distanceSquared) : -(upper - std::sqrt(distanceSquared));
        result.position = center + away * amount;
        result.direction = normal * -1;
    }
    return result;
}
} // namespace rq
