// SPDX-License-Identifier: AGPL-3.0-or-later
#include "collision.hpp"
#include <array>
#include <limits>
#include <numeric>
namespace rq {
namespace {
float axis(Vec3 v, int a) {
    return a == 0 ? v.x : a == 1 ? v.y : v.z;
}
Vec3 minimum(Vec3 a, Vec3 b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}
Vec3 maximum(Vec3 a, Vec3 b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
}
bool finite(Vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
bool box(Vec3 o, Vec3 d, Vec3 lo, Vec3 hi, float limit) {
    float near = 0, far = limit;
    for (int a = 0; a < 3; a++) {
        float v = axis(d, a), p = axis(o, a);
        if (std::abs(v) < 1e-10f) {
            if (p < axis(lo, a) || p > axis(hi, a))
                return false;
            continue;
        }
        float t0 = (axis(lo, a) - p) / v, t1 = (axis(hi, a) - p) / v;
        if (t0 > t1)
            std::swap(t0, t1);
        near = std::max(near, t0);
        far = std::min(far, t1);
        if (near > far)
            return false;
    }
    return true;
}
} // namespace
CollisionWorld::CollisionWorld(std::vector<CollisionTriangle> data, uint32_t flags)
    : triangles(std::move(data)), requiredFlags(flags) {
    if (triangles.size() > 2000000)
        throw std::runtime_error("Collision size limit");
    for (const auto &t : triangles)
        if (!finite(t.a) || !finite(t.b) || !finite(t.c))
            throw std::runtime_error("Invalid collision coordinate");
    gameTriangles.reserve(triangles.size());
    for (const auto &t : triangles) {
        Vec3 a = t.hasGameVertices ? t.gameVertices[0] : vrToGame(t.a);
        Vec3 b = t.hasGameVertices ? t.gameVertices[1] : vrToGame(t.b);
        Vec3 c = t.hasGameVertices ? t.gameVertices[2] : vrToGame(t.c);
        if (!finite(a) || !finite(b) || !finite(c))
            throw std::runtime_error("Invalid game collision coordinate");
        gameTriangles.push_back({a, b, c, originalCollisionPlane(a, b, c)});
    }
    for (unsigned i = 0; i < triangles.size(); ++i)
        if (triangles[i].meshId)
            meshTriangles.emplace(triangles[i].meshId, i);
    order.resize(triangles.size());
    std::iota(order.begin(), order.end(), 0);
    nodes.reserve(triangles.size() / 2 + 1);
    if (!triangles.empty())
        build(0, unsigned(triangles.size()));
    for (unsigned i = 0; i < triangles.size(); ++i)
        if (triangles[i].transformNode >= 0)
            animatedTriangles.push_back(i);
    // Reverse node order is children-before-parents for this depth-first tree.
    std::vector<bool> affected(nodes.size());
    for (size_t n = nodes.size(); n-- > 0;) {
        const auto &node = nodes[n];
        if (node.count) {
            for (unsigned i = node.begin; i < node.begin + node.count; ++i)
                affected[n] = affected[n] || triangles[order[i]].transformNode >= 0;
        } else
            affected[n] = affected[node.left] || affected[node.right];
        if (affected[n])
            animatedNodes.push_back(unsigned(n));
    }
}
void CollisionWorld::updateTransforms(const std::vector<Mat4> &worldTransforms) {
    for (unsigned i : animatedTriangles) {
        const auto &source = triangles[i];
        const auto delta = worldTransforms.at(source.transformNode) * source.inverseBind;
        const auto &v = source.gameVertices;
        const Vec3 a = delta.point(source.hasGameVertices ? v[0] : vrToGame(source.a)),
                   b = delta.point(source.hasGameVertices ? v[1] : vrToGame(source.b)),
                   c = delta.point(source.hasGameVertices ? v[2] : vrToGame(source.c));
        if (!finite(a) || !finite(b) || !finite(c))
            throw std::runtime_error("Invalid animated collision");
        gameTriangles[i] = {a, b, c, originalCollisionPlane(a, b, c)};
    }
    for (unsigned index : animatedNodes) {
        auto &node = nodes[index];
        if (node.count) {
            node.lo = {INFINITY, INFINITY, INFINITY};
            node.hi = {-INFINITY, -INFINITY, -INFINITY};
            for (unsigned i = node.begin; i < node.begin + node.count; ++i) {
                const auto &t = gameTriangles[order[i]];
                node.lo = minimum(node.lo, minimum(t.a, minimum(t.b, t.c)));
                node.hi = maximum(node.hi, maximum(t.a, maximum(t.b, t.c)));
            }
        } else {
            node.lo = minimum(nodes[node.left].lo, nodes[node.right].lo);
            node.hi = maximum(nodes[node.left].hi, nodes[node.right].hi);
        }
    }
}
RayHit CollisionWorld::surface(uint32_t meshId) const {
    auto it = meshTriangles.find(meshId);
    if (it == meshTriangles.end())
        return {};
    const auto &t = triangles[it->second];
    RayHit result;
    result.hit = true;
    result.surfaceFlags = t.surfaceFlags;
    result.behaviorFlags = t.behaviorFlags;
    result.meshId = t.meshId;
    result.clearCollisionFlags = t.clearCollisionFlags;
    result.setCollisionFlags = t.setCollisionFlags;
    return result;
}
unsigned CollisionWorld::build(unsigned begin, unsigned end) {
    unsigned index = unsigned(nodes.size());
    Node node;
    node.lo = {INFINITY, INFINITY, INFINITY};
    node.hi = {-INFINITY, -INFINITY, -INFINITY};
    node.begin = begin;
    node.count = end - begin;
    for (unsigned i = begin; i < end; i++) {
        const auto &t = gameTriangles[order[i]];
        node.lo = minimum(node.lo, minimum(t.a, minimum(t.b, t.c)));
        node.hi = maximum(node.hi, maximum(t.a, maximum(t.b, t.c)));
    }
    nodes.push_back(node);
    if (end - begin > 8) {
        Vec3 extent = node.hi - node.lo;
        int a = extent.x > extent.y ? 0 : 1;
        if (extent.z > axis(extent, a))
            a = 2;
        unsigned mid = begin + (end - begin) / 2;
        std::nth_element(order.begin() + begin, order.begin() + mid, order.begin() + end,
                         [&](unsigned l, unsigned r) {
                             const auto &x = gameTriangles[l];
                             const auto &y = gameTriangles[r];
                             return axis(x.a + x.b + x.c, a) < axis(y.a + y.b + y.c, a);
                         });
        unsigned left = build(begin, mid), right = build(mid, end);
        nodes[index].left = left;
        nodes[index].right = right;
        nodes[index].count = 0;
    }
    return index;
}
RayHit CollisionWorld::raycast(Vec3 origin, Vec3 direction, float maxDistance, bool forceBothFaces,
                               uint32_t meshFilter, uint32_t extraRequired, uint32_t anyMask) const {
    auto result = raycastGame(vrToGame(origin), vrDirectionToGame(normalize(direction)), maxDistance * 100,
                              forceBothFaces, meshFilter, extraRequired, anyMask);
    result.distance *= .01f;
    result.point = gameToVR(result.point);
    result.normal = gameDirectionToVR(result.normal);
    return result;
}
RayHit CollisionWorld::raycastGame(Vec3 origin, Vec3 direction, float maxDistance, bool forceBothFaces,
                                   uint32_t meshFilter, uint32_t extraRequired, uint32_t anyMask) const {
    RayHit result;
    result.distance = maxDistance;
    if (nodes.empty() || !finite(origin) || !finite(direction) || !std::isfinite(maxDistance) ||
        maxDistance <= 0 || length(direction) < 1e-8f)
        return result;
    // Original callers supply their unit vector. Renormalizing changes edge hits.
    Vec3 d = direction;
    unsigned selected = unsigned(triangles.size());
    std::array<unsigned, 64> stack{};
    unsigned count = 1;
    while (count) {
        const auto &node = nodes[stack[--count]];
        if (!box(origin, d, node.lo, node.hi, std::nextafter(result.distance, INFINITY)))
            continue;
        if (!node.count) {
            if (count + 2 > stack.size())
                throw std::runtime_error("Collision traversal stack limit");
            stack[count++] = node.left;
            stack[count++] = node.right;
            continue;
        }
        for (unsigned i = node.begin; i < node.begin + node.count; i++) {
            unsigned index = order[i];
            const auto &t = triangles[index];
            if (meshFilter && t.meshId != meshFilter)
                continue;
            // CollideRayWithMesh bypasses scene-node masks for the cached mesh.
            if (!meshFilter && t.collisionPath &&
                !t.collisionPath->accepts(requiredFlags | extraRequired, anyMask,
                                         sceneFlags ? &sceneFlags->collision : nullptr))
                continue;
            const auto &g = gameTriangles[index];
            float distance = maxDistance;
            Vec3 point, normal;
            if (!originalRayTriangle(g.a, g.b, g.c, g.plane, origin, d, maxDistance,
                                     forceBothFaces ? 3 : t.acceptedFaces, distance, point, normal) ||
                distance > result.distance || (distance == result.distance && index >= selected))
                continue;
            // The original retains the first face at equal distance. BVH order
            // must not change which mesh's surface flags and normal are chosen.
            selected = index;
            result.hit = true;
            result.distance = distance;
            result.point = point;
            result.normal = normal;
            result.surfaceFlags = t.surfaceFlags;
            result.behaviorFlags = t.behaviorFlags;
            result.meshId = t.meshId;
            result.clearCollisionFlags = t.clearCollisionFlags;
            result.setCollisionFlags = t.setCollisionFlags;
        }
    }
    return result;
}
SphereContact CollisionWorld::sphereGame(Vec3 center, float radius, Vec3 up, uint32_t extraRequired,
                                         uint32_t anyMask) const {
    OriginalSphereQuery query(center, radius, up);
    SphereContact result;
    result.resolution.position = center;
    if (nodes.empty())
        return result;
    Vec3 point = center;
    float limit = radius * radius;
    std::array<unsigned, 64> stack{};
    unsigned count = 1;
    std::vector<unsigned> candidates;
    candidates.reserve(32);
    while (count) {
        const auto &node = nodes[stack[--count]];
        Vec3 nearest{std::clamp(point.x, node.lo.x, node.hi.x), std::clamp(point.y, node.lo.y, node.hi.y),
                     std::clamp(point.z, node.lo.z, node.hi.z)};
        if (dot(point - nearest, point - nearest) > limit)
            continue;
        if (!node.count) {
            if (count + 2 > stack.size())
                throw std::runtime_error("Sphere traversal stack limit");
            stack[count++] = node.left;
            stack[count++] = node.right;
        } else {
            for (unsigned i = node.begin; i < node.begin + node.count; ++i)
                candidates.push_back(order[i]);
        }
    }
    // RecordClosestHit has a deliberate near-tie rule; retain original face order.
    std::sort(candidates.begin(), candidates.end());
    for (unsigned index : candidates) {
        const auto &t = triangles[index];
            if (t.collisionPath &&
                !t.collisionPath->accepts(requiredFlags | extraRequired, anyMask,
                                         sceneFlags ? &sceneFlags->collision : nullptr))
            continue;
        if (!(t.acceptedFaces & 3))
            continue;
        auto &g = gameTriangles[index];
        Vec3 a = g.a, b = g.b, c = g.c;
        if ((t.acceptedFaces & 3) == 2)
            std::swap(b, c);
        auto plane = originalCollisionPlane(a, b, c);
        Vec3 n = plane.normal;
        if (length(n) < .5f)
            continue;
        query.triangle(a, b, c, n, plane.offset, (t.acceptedFaces & 3) == 3, index);
    }
    result.resolution = query.resolve();
    if (result.resolution.hit && query.selectedFace < triangles.size()) {
        const auto &t = triangles[query.selectedFace];
        auto &surface = result.surface;
        surface.hit = true;
        surface.distance = length(center - result.resolution.point);
        surface.point = result.resolution.point;
        surface.normal = result.resolution.normal;
        surface.surfaceFlags = t.surfaceFlags;
        surface.behaviorFlags = t.behaviorFlags;
        surface.meshId = t.meshId;
        surface.clearCollisionFlags = t.clearCollisionFlags;
        surface.setCollisionFlags = t.setCollisionFlags;
    }
    return result;
}
RayHit TrackQueries::raycast(Vec3 origin, Vec3 direction, float maxDistance, uint32_t meshFilter) const {
    return world.raycastGame(origin, direction, maxDistance, false, meshFilter, extraRequired, anyMask);
}
GroundContact TrackQueries::ground(Vec3 position, Vec3 worldDown, Vec3 up, bool magnet, uint32_t splineMesh,
                                   bool fullRaycast) const {
    // Original VA 0x004772f0: the fallback retains the first cast's origin.
    Vec3 down = magnet ? up * -1.f : worldDown;
    Vec3 origin = position - down * 2;
    RayHit hit;
    if (splineMesh && !fullRaycast)
        hit = raycast(origin, down, 10000, splineMesh);
    if (!hit.hit)
        hit = raycast(origin, down, 10000);
    if (!hit.hit && magnet)
        hit = raycast(origin, worldDown, 10000);
    GroundContact contact;
    if (hit.hit) {
        contact.hit = true;
        contact.distance = hit.distance - 2;
        contact.groundZ = hit.point.z;
        contact.normal = hit.normal;
        contact.surface = hit;
    }
    return contact;
}
bool TrackQueries::slideMove(Vec3 &proposed, Vec3 previous, Vec3 *normal) const {
    // Original VA 0x0044acb0: stop the normal component, preserve tangential movement.
    Vec3 delta = proposed - previous;
    float distance = length(delta);
    if (distance <= .001f)
        return false;
    RayHit hit = raycast(previous, delta * (1 / distance), distance);
    if (!hit.hit)
        return false;
    float push = dot(hit.normal, hit.point) - dot(hit.normal, proposed) + 2;
    proposed = proposed + hit.normal * push;
    if (normal)
        *normal = hit.normal;
    return true;
}
bool TrackQueries::blockMove(Vec3 &proposed, Vec3 previous) const {
    // Original VA 0x0044abc0: reject the full move after the contact adjustment.
    Vec3 delta = proposed - previous;
    float distance = length(delta);
    if (distance <= .001f || !raycast(previous, delta * (1 / distance), distance).hit)
        return false;
    proposed = previous;
    return true;
}
SphereContact TrackQueries::scrapeMove(Vec3 &proposed, Vec3 previous, float radius, Vec3 up,
                                       float manualTilt) const {
    // Original 0x477940: two capped-sphere contacts, then block movement through a wall.
    radius = std::max(1.5f, radius - radius * .75f * std::abs(manualTilt));
    auto first = world.sphereGame(proposed, radius, up, extraRequired, anyMask);
    if (first.resolution.hit) {
        proposed = first.resolution.position;
        auto second = world.sphereGame(proposed, radius, up, extraRequired, anyMask);
        if (second.resolution.hit)
            proposed = second.resolution.position;
    }
    blockMove(proposed, previous);
    return first;
}
} // namespace rq
