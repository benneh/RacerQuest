// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "collision.hpp"
#include <map>
namespace rq {
struct RouteMeshBinding {
    int anchor = 0;
    bool ambiguous = false;
    uint32_t surfaceFlags = 0;
};
struct TrackRoute {
    Route route;
    RouteProgress progress;
    std::vector<uint32_t> sampleMeshes;
    std::map<uint32_t, RouteMeshBinding> meshBindings;
    TrackRoute(Route r, const CollisionWorld &world);
    uint32_t meshAt(const RouteCursor &cursor) const;
    // Original 0x47fbb0: -1 ambiguous, 0 unchanged, 1 rebound. -2 native work limit.
    int rebind(RouteCursor &cursor, Vec3 position, Vec3 previous, const RayHit &ground, uint32_t flags1,
               double dt) const;
    bool recoveryPose(RouteCursor &cursor, RoutePose &pose, const TrackQueries &world) const;
};
} // namespace rq
