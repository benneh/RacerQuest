// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include "ray_collision.hpp"
#include "sphere_collision.hpp"
#include <functional>
#include <unordered_map>
namespace rq {
struct RayHit {
    bool hit = false;
    float distance = 0;
    Vec3 point, normal;
    uint32_t surfaceFlags = 0;
    uint16_t behaviorFlags = 0;
    uint32_t meshId = 0, clearCollisionFlags = 0, setCollisionFlags = 0;
};
struct SphereContact {
    SphereResolution resolution;
    RayHit surface;
};
// Median-split BVH with refitted animated branches in original game coordinates. raycast() remains a
// decoder-coordinate convenience API; physics uses raycastGame() directly.
class CollisionWorld {
    struct Node {
        Vec3 lo, hi;
        unsigned begin = 0, count = 0, left = 0, right = 0;
    };
    std::vector<CollisionTriangle> triangles;
    struct GameTriangle {
        Vec3 a, b, c;
        CollisionPlane plane;
    };
    std::vector<GameTriangle> gameTriangles;
    std::vector<unsigned> order;
    std::vector<Node> nodes;
    std::vector<unsigned> animatedTriangles, animatedNodes;
    std::unordered_map<uint32_t, unsigned> meshTriangles;
    uint32_t requiredFlags;
    std::shared_ptr<const SceneFlagOverrides> sceneFlags;
    unsigned build(unsigned begin, unsigned end);

  public:
    bool globalTriggers = false;
    std::function<void(uint32_t, Vec3, Vec3, float, bool, unsigned, const TrackImpactCallback &,
                       const TrackTriggerActor &)> trigger;
    explicit CollisionWorld(std::vector<CollisionTriangle> data, uint32_t requiredFlags = 0x12);
    void setSceneFlags(std::shared_ptr<const SceneFlagOverrides> flags) {
        sceneFlags = std::move(flags);
    }
    // Refit affected leaves/ancestors in place; authored rest vertices remain immutable.
    void updateTransforms(const std::vector<Mat4> &worldTransforms);
    RayHit raycast(Vec3 origin, Vec3 direction, float maxDistance, bool forceBothFaces = false,
                   uint32_t meshFilter = 0, uint32_t extraRequired = 0, uint32_t anyMask = 0xffffffff) const;
    RayHit raycastGame(Vec3 origin, Vec3 direction, float maxDistance, bool forceBothFaces = false,
                       uint32_t meshFilter = 0, uint32_t extraRequired = 0,
                       uint32_t anyMask = 0xffffffff) const;
    // Metadata only; no contact point or normal. Used for cached spline surfaces.
    RayHit surface(uint32_t meshId) const;
    // Capped sphere input/output remain in original game coordinates (Z up).
    SphereContact sphereGame(Vec3 center, float radius, Vec3 up, uint32_t extraRequired = 0,
                             uint32_t anyMask = 0xffffffff) const;
    size_t triangleCount() const {
        return triangles.size();
    }
};
// Bridge to the original physics: positions/distances use game units and Z is up.
// Queries apply authored/event ancestor flags and per-racer masks to decoded geometry.
// Animated transforms refit the world; direct cached-mesh queries bypass node masks as in retail.
struct GroundContact {
    bool hit = false;
    float distance = 100000, groundZ = -10000;
    Vec3 normal{0, 0, 1};
    RayHit surface;
};
class TrackQueries {
    const CollisionWorld &world;
    uint32_t extraRequired = 0, anyMask = 0xffffffff;

  public:
    explicit TrackQueries(const CollisionWorld &world) : world(world) {}
    uint32_t globalTriggerToken() const {
        return world.globalTriggers ? globalTrackTriggerToken : 0;
    }
    TrackQueries forVehicle(uint32_t toggles, float speed) const {
        auto query = *this;
        query.extraRequired = speed > 150 ? 4 : 0;
        query.anyMask = toggles;
        return query;
    }
    RayHit raycast(Vec3 origin, Vec3 direction, float maxDistance, uint32_t meshFilter = 0) const;
    RayHit surface(uint32_t meshId) const {
        return world.surface(meshId);
    }
    void trigger(uint32_t mesh, Vec3 current, Vec3 previous, float speed, bool local, unsigned lap,
                 const TrackImpactCallback &impact = {}, const TrackTriggerActor &actor = {}) const {
        if (world.trigger)
            world.trigger(mesh, current, previous, speed, local, lap, impact, actor);
    }
    GroundContact ground(Vec3 position, Vec3 worldDown, Vec3 up, bool magnet, uint32_t splineMesh = 0,
                         bool fullRaycast = false) const;
    bool slideMove(Vec3 &proposed, Vec3 previous, Vec3 *normal = nullptr) const;
    bool blockMove(Vec3 &proposed, Vec3 previous) const;
    SphereContact scrapeMove(Vec3 &proposed, Vec3 previous, float radius, Vec3 up, float manualTilt) const;
};
} // namespace rq
